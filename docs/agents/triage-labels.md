# Triage Labels

The skills speak in terms of five canonical triage roles. This file maps those roles to the actual label strings used in this repo's issue tracker.

| Label in mattpocock/skills | Label in our tracker | Meaning                                  |
| -------------------------- | -------------------- | ---------------------------------------- |
| `needs-triage`             | `needs-triage`       | Maintainer needs to evaluate this issue  |
| `needs-info`               | `needs-info`         | Waiting on reporter for more information |
| `ready-for-agent`          | `ready-for-dev`      | Approved by the maintainer for development |
| `ready-for-human`          | `ready-for-human`    | Requires human implementation            |
| `wontfix`                  | `wontfix`            | Will not be actioned                     |

When a skill mentions a role (e.g. "apply the AFK-ready triage label"), use the corresponding label string from this table.

Edit the right-hand column to match whatever vocabulary you actually use.

## Who may apply `ready-for-dev`

`ready-for-dev` is what promotes a public issue to the development team, so it is a trust boundary. Only the owner applies it. A synchronisation job copies the title and body of the approved issue to a private tracker, once; comments are never copied, and later edits of the public text are not propagated (the owner re-validates them). A label applied by anyone else is ignored and reported to the owner.

Dev agents work from the private tracker and do not read this repository's issues. Support agents (public side) never apply `ready-for-dev`.

## Area labels

- `ha-integration`: the Native Home Assistant integration, whose code lives in [`vistorx/ha-catwandconnect`](https://github.com/vistorx/ha-catwandconnect). Its bugs are reported in that repository (ADR 0010), with the same triage labels. The label stays here for the issues opened before that, and for work that spans both repositories. A new integration bug opened here by mistake is transferred there by the maintainer, before `ready-for-dev` is applied.

## References from a pull request

`Fixes #N` closes an issue of the same repository. For an issue of the other one, write its full name: `Fixes vistorx/CatWandConnect#N` or `Fixes vistorx/ha-catwandconnect#N`.
