# DAWN RUN AI server

Small Node server (no packages) that sits between the host's game and Gemini. Only the host's game calls it. The game plays start to finish without it: every call has a 3 second timeout and a rule-based fallback.

## Setup (host only)

1. Copy `DawnRun/.env.example` to `DawnRun/.env` (git-ignored) and fill in:
   - `OPENROUTER_API_KEY`: your OpenRouter key, or `GEMINI_API_KEY` for direct Gemini access. Never commit it or paste it in chat. OpenRouter takes priority if both are set.
   - `DAWNRUN_AI_SECRET`: any long random string. The game reads the same file to sign its calls.
2. Start the server: `node AIServer/server.mjs`
3. Host a run. The editor or game log shows `AI server http://127.0.0.1:8787 (on)`.

Test without a key: `DAWNRUN_AI_MOCK=1 node AIServer/server.mjs` gives canned answers.

OpenRouter defaults to `google/gemini-2.5-flash`; set `OPENROUTER_MODEL` in `.env` to choose another compatible model. This integration generates text. The current game shows subtitles and plays radio static; voice generation is a separate feature.

Turn the AI off in the game with `-NoAI`, or point it elsewhere with `-AIServer=http://host:port`.

## What it does

| Endpoint | Feature | Answer |
|---|---|---|
| `briefing` | AI1: Vale's opening line | `{line}` |
| `horde` | AI2: wave recipe every 20 s | `{recipe, warning}` |
| `ask` | AI3: Ask Vale (H key, 45 s team cooldown) | `{answer, ping}` |
| `news` | AI4: end-screen news and awards | `{headline, report, awards}` |
| `warmup` | first call, keeps the model warm | `{}` |

AI5, Squad Memory: the host's game saves short run summaries in `Saved/SquadMemory.txt` and sends the last 5 with each call.

## Safety

- Shared secret header, 120 requests per 5 minutes, bodies under 8 KB.
- Answers must match a JSON schema with only allowed values; anything else is a 502 and the game uses its rules.
- Story secrets are kept out of prompts and filtered out of answers.
- Player questions are cut to 120 characters, stripped of control characters, wrapped in delimiters, and never logged.

Packaged build: the game looks for `.env` in the project folder, which a packaged app does not have. Start the host from Terminal with the secret in its environment, for example `DAWNRUN_AI_SECRET=... Build/Packaged/DawnRun.app/Contents/MacOS/DawnRun`. Without it the packaged game runs on rules only.
