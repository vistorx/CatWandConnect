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

- `ha-integration`: the Native Home Assistant integration, whose code lives in [`vistorx/ha-catwandconnect`](https://github.com/vistorx/ha-catwandconnect) (no issues kept there, see ADR 0010). Add it when the bug form's area is *Home Assistant integration (HACS)*; fixes are PRs in that repository that reference the issue here as `vistorx/CatWandConnect#N`.
