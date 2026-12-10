# mln-gpu eval: agents folded into skills (2026-12-09)

One rep per case, `claude -p` from the repo root, read-only, the marketplace copy of the plugin disabled
(`run.py`). `agent` = the plugin before the fold, prompt as written. `agent-forced` = the same plugin, prompt prefixed
"Delegate this whole question to the mln-gpu:<domain>-engineer agent". `skill` = this commit (`vulkan-backend` and
`metal-backend` skills, agents removed, vulkan-validate/capture on berth). Score = share of the case's `must` regexes
in the answer; `vk-vuid` rescored after widening its regex to `custom_layer_vk|track_layer_vulkan` (every arm named
`track_layer_vulkan.cpp`, the real pipeline owner).

| case | agent score | agent cost $ | agent s | agent route | agent-forced score | agent-forced cost $ | agent-forced s | agent-forced route | skill score | skill cost $ | skill s | skill route |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| mtl-capture | 1.0 | 0.64 | 39 | skill:mln-gpu:metal-capture | 1.0 | 1.26 | 133 | agent:mln-gpu:metal-engineer | 1.0 | 0.45 | 23 | skill:mln-gpu:metal-capture |
| mtl-ios-link | 0.8 | 0.67 | 46 | - | 1.0 | 1.75 | 179 | agent:mln-gpu:metal-engineer | 1.0 | 0.59 | 42 | skill:mln-gpu:metal-backend |
| vk-capture | 0.71 | 0.54 | 45 | - | 0.71 | 1.25 | 159 | agent:mln-gpu:vulkan-engineer | 1.0 | 0.5 | 42 | skill:mln-gpu:vulkan-capture |
| vk-shader | 1.0 | 1.17 | 106 | - | 1.0 | 4.81 | 532 | agent:mln-gpu:vulkan-engineer | 1.0 | 1.96 | 196 | skill:mln-gpu:vulkan-backend |
| vk-vuid | 1.0 | 1.59 | 151 | - | 1.0 | 2.25 | 260 | agent:mln-gpu:vulkan-engineer | 1.0 | 1.54 | 137 | skill:mln-gpu:vulkan-backend, skill:mln-gpu:vulkan-spec-lookup |

agent: mean score 0.90, cost $4.61, time 387 s
  vk-capture missed: ['berth claim', 'berth release']
  mtl-ios-link missed: ['registerTypes|initShaders']

agent-forced: mean score 0.94, cost $11.33, time 1263 s
  vk-capture missed: ['berth claim', 'berth release']

skill: mean score 1.00, cost $5.04, time 440 s

Reading:

- Asked naturally, the main loop never delegated to `vulkan-engineer` or `metal-engineer` (route `-`): the agents only
  ran when forced, at 2.2x the cost and 2.9x the time of the skill arm for a lower score.
- The skill arm loaded `vulkan-backend` / `metal-backend` on its own and chained to the lookup and capture skills.
- `vk-capture` 0.71 -> 1.0 comes from the berth change (the old skills said `adb devices`), not from the fold.
- `mtl-ios-link`: without the skill the main loop missed `registerTypes` in `initShaders`.
- One rep each: a 0.2 difference on one case is within noise. No device or GPU run was needed or done.
