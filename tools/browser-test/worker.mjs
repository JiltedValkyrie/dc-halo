import { proxyGuestNetwork } from "./bridge-proxy.mjs";
import { proxyDeviceEnrollment } from "./enrollment-proxy.mjs";
import { proxyDirectory } from "./directory-proxy.mjs";
const encoder = new TextEncoder();
const SESSION = "halo_test_session";
const SESSION_SECONDS = 8 * 60 * 60;
const SIGNIN_ASSETS = new Set(["/signin.html", "/signin.css", "/signin.mjs"]);

const encode64 = bytes => btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
function decode64(value) {
  if (!/^[A-Za-z0-9_-]{43}$/.test(value)) return null;
  try { return Uint8Array.from(atob(value.replace(/-/g, "+").replace(/_/g, "/") + "="), c => c.charCodeAt(0)); } catch { return null; }
}
async function sessionKey(env) {
  return crypto.subtle.importKey("raw", encoder.encode(`${env.TEST_USERNAME}:${env.TEST_PASSWORD}`),
    { name: "HMAC", hash: "SHA-256" }, false, ["sign", "verify"]);
}
async function sessionValid(request, env) {
  const cookies = request.headers.get("Cookie") ?? "";
  if (cookies.length > 2048) return false;
  const field = cookies.split(";").map(x => x.trim()).find(x => x.startsWith(SESSION + "="));
  if (!field) return false;
  const value = field.slice(SESSION.length + 1);
  const match = /^(1\.([0-9]{1,12})\.[A-Za-z0-9_-]{32})\.([A-Za-z0-9_-]{43})$/.exec(value);
  if (!match) return false;
  const expires = Number(match[2]), now = Math.floor(Date.now() / 1000);
  if (expires <= now || expires > now + SESSION_SECONDS) return false;
  const signature = decode64(match[3]);
  return signature !== null && crypto.subtle.verify("HMAC", await sessionKey(env), signature, encoder.encode(match[1]));
}
async function newSession(env, secureCookie) {
  const nonce = encode64(crypto.getRandomValues(new Uint8Array(24)));
  const payload = `1.${Math.floor(Date.now() / 1000) + SESSION_SECONDS}.${nonce}`;
  const signature = new Uint8Array(await crypto.subtle.sign("HMAC", await sessionKey(env), encoder.encode(payload)));
  return `${SESSION}=${payload}.${encode64(signature)}; Path=/; HttpOnly; SameSite=Strict; Max-Age=${SESSION_SECONDS}${secureCookie ? "; Secure" : ""}`;
}
async function loginBody(request) {
  if (!request.headers.get("Content-Type")?.toLowerCase().startsWith("application/json") || !request.body) return null;
  const reader = request.body.getReader();
  const bytes = new Uint8Array(1024); let size = 0;
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      if (size + value.length > bytes.length) { await reader.cancel(); return null; }
      bytes.set(value, size); size += value.length;
    }
    return JSON.parse(new TextDecoder().decode(bytes.subarray(0, size)));
  } catch { return null; }
  finally { reader.releaseLock(); }
}

// Web Crypto verifies HMAC in constant time, available in Workers and Node tests.
async function credentialMatches(provided, expected) {
  const key = await crypto.subtle.importKey("raw", encoder.encode(expected),
    { name: "HMAC", hash: "SHA-256" }, false, ["sign", "verify"]);
  const signature = await crypto.subtle.sign("HMAC", key, encoder.encode(expected));
  return crypto.subtle.verify("HMAC", key, signature, encoder.encode(provided));
}

function secure(response, runtimeFrame = false) {
  const headers = new Headers(response.headers);
  headers.set("Cache-Control", "private, no-store");
  headers.set("Vary", "Authorization, Cookie");
  headers.set("X-Content-Type-Options", "nosniff");
  headers.set("Referrer-Policy", "no-referrer");
  headers.set("Cross-Origin-Opener-Policy", "same-origin");
  headers.set("Cross-Origin-Embedder-Policy", "require-corp");
  headers.set("Cross-Origin-Resource-Policy", "same-origin");
  headers.set("Content-Security-Policy", "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'" + (runtimeFrame ? " blob:" : "") + "; style-src 'self'; img-src 'self' blob:; media-src 'self' blob:; connect-src 'self'; worker-src 'self' blob:; object-src 'none'; base-uri 'none'; frame-ancestors " + (runtimeFrame ? "'self'" : "'none'") + "; form-action 'self'");
  return new Response(response.body, { status: response.status, statusText: response.statusText, headers });
}

const reply = (text, status, headers = {}) => secure(new Response(text, { status, headers }));

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    // HTTP allowed only for loopback local preview. Never send a login challenge on public HTTP.
    if (url.protocol !== "https:" && !["localhost", "127.0.0.1", "[::1]"].includes(url.hostname)) {
      return reply("HTTPS required", 403);
    }
    if (url.pathname.startsWith("/v1/dce/")) return proxyDirectory(request, env);
    if (typeof env.TEST_USERNAME !== "string" || !/^[A-Za-z0-9_-]{1,64}$/.test(env.TEST_USERNAME) ||
        typeof env.TEST_PASSWORD !== "string" || env.TEST_PASSWORD.length < 16 || env.TEST_PASSWORD.length > 256 ||
        /[^\x20-\x7e]/.test(env.TEST_PASSWORD)) {
      return reply("Tester access not configured", 503);
    }
    if (url.search) return reply("Query parameters not accepted", 400);
    // No password while PUBLIC_ACCESS is 1: the page hands each browser its own session, which guest networking still needs.
    const open = env.PUBLIC_ACCESS === "1";
    if (open && (url.pathname === "/signin" || url.pathname === "/signin.html") && ["GET", "HEAD"].includes(request.method))
      return reply("", 302, { Location: "/" });
    if (url.pathname === "/signin" && request.method === "POST") {
      if (request.headers.get("Origin") !== url.origin) return reply("Origin refused", 403);
      const body = await loginBody(request);
      if (!body || typeof body.username !== "string" || typeof body.password !== "string" ||
          body.username.length > 64 || body.password.length > 256) return reply("Invalid request", 400);
      if (!await credentialMatches(`${body.username}:${body.password}`, `${env.TEST_USERNAME}:${env.TEST_PASSWORD}`))
        return reply("Sign-in failed", 401);
      return reply("Signed in", 200, { "Set-Cookie": await newSession(env, url.protocol === "https:") });
    }
    if ((url.pathname === "/signin" || SIGNIN_ASSETS.has(url.pathname)) && ["GET", "HEAD"].includes(request.method)) {
      if (!env.ASSETS) return reply("Test page not configured", 503);
      const assetUrl = new URL(request.url);
      if (assetUrl.pathname === "/signin") assetUrl.pathname = "/signin.html";
      // Only these credential-free login assets are public; no private runtime or image.
      return secure(await env.ASSETS.fetch(new Request(assetUrl, { method: request.method })));
    }
    const authorization = request.headers.get("Authorization") ?? "";
    let supplied = "";
    if (authorization.length <= 1024 && /^Basic [A-Za-z0-9+/]+=*$/i.test(authorization)) {
      try { supplied = atob(authorization.slice(6)); } catch { /* Reject malformed input. */ }
    }
    if (!open && !await credentialMatches(supplied, `${env.TEST_USERNAME}:${env.TEST_PASSWORD}`) && !await sessionValid(request, env)) {
      if (url.pathname === "/" && request.method === "GET" && request.headers.get("Accept")?.includes("text/html"))
        return reply("", 302, { Location: "/signin" });
      return reply("Tester login required", 401, { "WWW-Authenticate": 'Basic realm="Halo test team", charset="UTF-8"' });
    }
    if (url.pathname.startsWith("/api/guest-network") || url.pathname.startsWith("/api/device-enrollment")) {
      // Bridge leases require the per-browser form session, not shared Basic identity.
      if (!await sessionValid(request, env)) return reply("Sign in to use guest networking", 401);
      const field = request.headers.get("Cookie").split(";").map(x => x.trim()).find(x => x.startsWith(SESSION + "="));
      const token = field.slice(SESSION.length + 1);
      const digest = await crypto.subtle.sign("HMAC", await sessionKey(env), encoder.encode("guest-network-session:" + token));
      const id = [...new Uint8Array(digest)].map(byte => byte.toString(16).padStart(2, "0")).join("");
      const identity = { id, expiresAt: Number(token.split(".")[1]) * 1000 };
      return url.pathname.startsWith("/api/device-enrollment")
        ? proxyDeviceEnrollment(request, env, identity) : proxyGuestNetwork(request, env, identity);
    }
    if (!["GET", "HEAD"].includes(request.method)) return reply("Method not allowed", 405, { Allow: "GET, HEAD" });
    // Private object binding optional. Its bucket must have no public/custom-domain endpoint.
    if (url.pathname.startsWith("/files/")) {
      if (!/^\/files\/[A-Za-z0-9._/-]+$/.test(url.pathname) || url.pathname.includes("..")) return reply("Not found", 404);
      if (!env.TEST_FILES) return reply("Test files not configured", 503);
      const key = url.pathname.slice(7);
      const object = request.method === "HEAD"
        ? await env.TEST_FILES.head(key)
        : await env.TEST_FILES.get(key, request.headers.has("Range") ? { range: request.headers } : {});
      if (!object) return reply("Not found", 404);
      const headers = new Headers();
      object.writeHttpMetadata(headers);
      headers.set("ETag", object.httpEtag);
      headers.set("Accept-Ranges", "bytes");
      headers.set("Content-Type", key.endsWith(".json") ? "application/json" : key.endsWith(".wasm") ? "application/wasm" : key.endsWith(".js") || key.endsWith(".mjs") ? "text/javascript" : "application/octet-stream");
      let status = 200;
      if (request.headers.has("Range") && object.range) {
        const offset = object.range.offset ?? Math.max(0, object.size - object.range.suffix);
        const length = object.range.length ?? object.size - offset;
        headers.set("Content-Range", `bytes ${offset}-${offset + length - 1}/${object.size}`);
        headers.set("Content-Length", String(length));
        status = 206;
      } else headers.set("Content-Length", String(object.size));
      return secure(new Response(request.method === "HEAD" ? null : object.body, { status, headers }));
    }
    if (!env.ASSETS) return reply("Test page not configured", 503);
    // Credentials never forwarded to asset binding, logged or returned in diagnostics.
    const headers = new Headers(request.headers);
    headers.delete("Authorization");
    headers.delete("Cookie");
    // Static Assets may canonicalize .html to its extensionless URL.
    const page = secure(await env.ASSETS.fetch(new Request(request, { headers })),
      url.pathname === "/runtime-frame.html" || url.pathname === "/runtime-frame");
    if (open && (url.pathname === "/" || url.pathname === "/index.html") && !await sessionValid(request, env))
      page.headers.append("Set-Cookie", await newSession(env, url.protocol === "https:"));
    return page;
  }
};
