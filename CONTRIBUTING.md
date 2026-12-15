# Contributing

Open Cortado pull requests against the main branch of [BetaZay/Cortado](https://github.com/BetaZay/Cortado).
Before submitting a pull request, please read and follow our code style guidelines listed in [CODING_STYLE.md](/CODING_STYLE.md).

If coding isn't your thing, testing games and making detailed bug reports or updating the (usually outdated) compatibility wiki is also appreciated!

## Bringing in Cemu fixes

The `upstream` branch holds an unmodified snapshot of [cemu-project/Cemu](https://github.com/cemu-project/Cemu). Cortado development and releases use `main`.

In this example `origin` points to official Cemu and `betazay` points to `https://github.com/BetaZay/Cortado.git`. Check `git remote -v` first. A fresh clone of Cortado usually names the Cortado remote `origin`.

```sh
git fetch origin main
git fetch betazay
git push betazay refs/remotes/origin/main:refs/heads/upstream
git log --cherry-pick --right-only --no-merges --oneline betazay/main...origin/main
git switch -c fix/selected-upstream-change betazay/main
git cherry-pick -x <commit>
```

Select the commits and their prerequisites, review the diff, and test both platforms. Keep the original author and commit reference. If the mirror cannot fast-forward, inspect the divergence before updating it.

#### AI-generated contributions:

For new contributors we ask that all code submitted is written and understood by a human. You can use AI for planning, designing, reviewing and for asking questions about the codebase, but the code itself needs to be written by you. As a small exception you can use IntelliSense-style AI code autocompletion for pure boilerplate code as long as it's only a small part of your submission. To further clarify, when we ask for "human written" that excludes letting an AI write the code and then paraphrasing it. In other words, we are asking for human effort.

Why this policy exists:

We have relatively low reviewing capacity and requiring human-written code increases the quality and trustworthiness of submitted pull requests. There are also general concerns with AI usage in emulation:
- LLMs tend to make up solutions that work on the surface but are generally not accurate in the emulation sense
- There is evidence that LLMs have been trained on leaked proprietary SDKs and we cannot verify the origin of the knowledge. This is especially a problem for core emulation logic

Please keep these points in mind when contributing to Cortado. Contributions that do not follow this policy may be rejected.
