# Packaged Mac playtest

Run this before distributing a new Apple silicon **Development** build:

    python3 Tools/mac_playtest.py "$HOME/Games/Dawn Run/Mission-Flow/DawnRun.app"

Point it at the app you are about to ship, not an older release. It checks the packaged main menu; a co-op client loading the mission on loopback; both scripted mission variants and both roof routes reaching extraction; and six checkpoint briefings playing in order with the dawn clock held. The roof route rolls independently, so duplicate rolls are skipped and incomplete coverage fails after ten launches. The default co-op port is 17936; override it with a free port using --port. Don't run two tests against the same app at the same time.

Each run keeps fresh logs and a result.json under ~/Games/Dawn Run/QA (override with --reports). A failure exits nonzero. The script stops only the processes it starts. It uses Unreal's existing development console hooks without installing a plugin or modifying the app.

This is a headless regression check, not a substitute for a rendered playthrough. It does not check how readable the live objective map looks, manual controls, co-op extraction, or connection across different Macs.
