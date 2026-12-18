# Security policy

## Supported versions

Fixes are made on the `main` branch and go into the next release. Before version 1.0 only the
newest release is supported.

| Version | Supported |
|---|---|
| The newest release | yes |
| Older releases | no |
| `main` | yes |

## Reporting a vulnerability

Please do **not** report security problems in a public issue, discussion or pull request.

Report them privately through GitHub: on the repository's **Security** tab, choose
**Report a vulnerability** (GitHub's private vulnerability reporting). Say what is affected,
how it can be triggered (the smallest input or steps you have), and what an attacker gains.

You can expect an acknowledgement within a week. Once the problem is understood we will agree
with you on a fix and on when it is made public, and credit you in the advisory unless you
prefer otherwise. This is a project maintained in spare time, so a fix may take a few weeks.

## What is in scope

The parts of the program that take input from outside are the ones that matter most:

- **Files it reads:** scenario files (`.stf`), the preferences file, Horizons data.
- **Programs that drive it:** `stf serve` and `spacetime_fabric --serve` take JSON-RPC 2.0
  and MCP messages on standard input and output, from the program that started them. They
  open no network port.
- **The C interface** (`include/stf/stf.h`, `libstf`), for input that it is documented to
  accept.

Problems in a dependency (Dawn, bgfx, GLFW, Dear ImGui, Eigen, nlohmann/json and the others
listed in the README) are best reported to that project; tell us as well if Spacetime Fabric
is affected, so we can update the pinned version.
