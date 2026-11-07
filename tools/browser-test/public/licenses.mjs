// SPDX-License-Identifier: MIT
// Link the source to the exact commit this site was deployed from, when stamp-source.py recorded one.
try {
  const response = await fetch("/source.json", { cache: "no-store" });
  const value = response.ok ? await response.json() : null;
  if (value && /^[0-9a-f]{40}$/.test(value.commit)) {
    const url = `https://github.com/lamb2k/dc-halo/tree/${value.commit}/tools/browser-test`;
    document.getElementById("source").href = url;
    document.getElementById("commit").textContent = `at commit ${value.commit.slice(0, 8)}`;
  }
} catch { /* the static link stays */ }
