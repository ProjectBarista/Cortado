# Contributing

Open Cortado pull requests against the main branch of [ProjectBarista/Cortado](https://github.com/ProjectBarista/Cortado).
Before submitting a pull request, please read and follow our code style guidelines listed in [CODING_STYLE.md](/CODING_STYLE.md).

If coding isn't your thing, testing games and making detailed bug reports or updating the (usually outdated) compatibility wiki is also appreciated!

## Bringing in Cemu fixes

The `upstream` branch holds an unmodified snapshot of [cemu-project/Cemu](https://github.com/cemu-project/Cemu). Cortado development and releases use `main`.

In this example `origin` points to official Cemu and `projectbarista` points to `https://github.com/ProjectBarista/Cortado.git`. Check `git remote -v` first. A fresh clone of Cortado usually names the Cortado remote `origin`.

```sh
git fetch origin main
git fetch projectbarista
git push projectbarista refs/remotes/origin/main:refs/heads/upstream
git log --cherry-pick --right-only --no-merges --oneline projectbarista/main...origin/main
git switch -c fix/selected-upstream-change projectbarista/main
git cherry-pick -x <commit>
```

Select the commits and their prerequisites, review the diff, and test both platforms. Keep the original author and commit reference. If the mirror cannot fast-forward, inspect the divergence before updating it.

## AI-assisted contributions

Cortado accepts AI-written code from new and returning contributors. Review every change you submit, make sure you understand how it works, and take responsibility for its correctness and origin. Be ready to explain implementation choices and address review feedback.

If AI generated a substantial part of your code, say which parts in the pull request and explain what you tested. Judge this by the role of the code in the change. A short generated fix that implements the main behavior can be substantial. Routine autocomplete, research and wording edits do not need a separate disclosure.

The same policy applies to the emulator core, including CPU, GPU and system libraries. Include relevant test results for core changes. Describe the workload or test case, the expected behavior and what you observed. For example, a graphics fix could include before-and-after captures of the affected scene, the renderer used and the results of a regression test.

These guidelines apply to Cortado. For changes submitted to [upstream Cemu](https://github.com/cemu-project/Cemu/blob/main/CONTRIBUTING.md), follow that project's contribution policy.
