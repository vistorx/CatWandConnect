# The browser works out the summer-time changes for the robot

The Schedule (#176) starts Play sessions at local times, so the robot has to know when its UTC offset changes, even if nobody opens its page that day. The Robot clock (ADR 0013) only had the offset of the moment.

We decided that whoever sets the clock also sends the time zone's offsets for the years to come, as a list of `[from, offset]` pairs: the browser finds them with `Intl`, the Native integration with Home Assistant's time zone data. Twelve pairs cover more than five years of summer time. The Schedule saves its own time zone with its list, chosen in Settings → Schedule and in flash with the slots, so the robot has them back at boot; a visitor's phone in another zone then gives only the time, and any page or Home Assistant in the robot's zone refreshes the list.

## Considered options

- **A POSIX TZ string from a table embedded in the Device interface** (the first plan). It costs flash, goes stale with the firmware while browsers are updated, needs a rule parser on the robot, and can't express zones whose changes follow no yearly rule.
- **NTP and the ESP32's own time functions.** Still a first outbound connection (ADR 0013), and still a POSIX string to find.

## Consequences

- No time zone table in the firmware or its pages, and the robot's part is a list lookup, tested with both changes. This amends the last consequence of ADR 0013: "today" stays right after a change.
- If a country changes its rules, the robot follows once a page is opened, or Home Assistant connects, with up-to-date time zone data.
- After the last pair the offset stays as it is: only a robot that gets the time for years from a client that sends no list could get there.
- A slot in the hour skipped in spring doesn't start that day; one in the hour repeated in autumn starts once, the first time.
