"""Read-only guard for the Enuncy maintainer's local commits and pushes."""
import json
import re
import subprocess

LOGIN = "Rennan-aex"
USER_ID = 294630637
IDENTITY = f"Rennan <{USER_ID}+{LOGIN}@users.noreply.github.com>"


def run(*args):
    return subprocess.check_output(args, encoding="utf-8").strip()


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def main():
    require(run("git", "branch", "--show-current") not in ("", "main"),
            "Switch to a task branch first.")
    for opts in ((), ("--push",)):
        remote = run("git", "remote", "get-url", "--all", *opts, "origin")
        require(re.fullmatch(r"(https://github\.com/|git@github\.com:)Rennan-aex/Enuncy(\.git)?",
                             remote, re.I), "Unexpected origin.")
    for field in ("GIT_AUTHOR_IDENT", "GIT_COMMITTER_IDENT"):
        require(run("git", "var", field).rsplit(" ", 2)[0] == IDENTITY,
                f"Incorrect {field}. Stop before commit or push.")
    account = json.loads(run("gh", "api", "--hostname", "github.com", "user",
                             "--jq", "{login: .login, id: .id}"))
    require(account == {"login": LOGIN, "id": USER_ID}, "Wrong GitHub account.")
    run("git", "merge-base", "origin/main", "HEAD")
    commits = run("git", "rev-list", "origin/main..HEAD").splitlines()
    for sha in commits:
        result = run("git", "show", "-s", "--format=%an <%ae>%n%cn <%ce>%n%B", sha)
        author, committer, message = result.split("\n", 2)
        require(author == committer == IDENTITY, f"Wrong identity in {sha}")
        require(not re.search(r"co[- ]?authored[- ]?by\s*:|generated (with|by) (an? )?(ai|claude|codex|copilot)",
                              message, re.I), f"Unexpected credit in {sha}")
    print(f"Verified {LOGIN} ({USER_ID}), {len(commits)} task commits.")


if __name__ == "__main__":
    main()
