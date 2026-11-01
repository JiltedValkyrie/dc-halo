# F105 converter hunk (junior, for senior to apply to tools/assets/convert_campaign.py after F98)

Runtime is in src/ai.c / src/ai.h (AI_OP_FOLLOW_AI = 36; encounter follow 2 + follow_ref; follow_tick follows the target reference's living actors; OpenCE ai_script.c:1556-1586, encounters.c:3594-3897).

1. `AI_OPS` (convert_campaign.py ~l.139): add `"ai_follow_target_ai": 36,` (after "ai_berserk": 35) with a comment `# 36: AI_OP_FOLLOW_AI (ai_script.c:1556): extra = the target ai reference (CAMPAIGN_NONE disables)`.
2. `AI_REF_ARG2` (~l.161): add `"ai_follow_target_ai"` so `extra = self.nodes[args[1]]["data"]` (the target reference) is emitted (~l.2125).
3. `tests/test_campaign_disc2.py:92`: `assertEqual(35, max(cc.AI_OPS.values()))` -> 36 (line 98, the enum count, is already 36).
4. Rebake b40 (skipped list drops the 3 ai_follow_target_ai rows; the audit JSON line count changes).
5. docs: the b40 limitations text (F95) loses the follow-target line.
