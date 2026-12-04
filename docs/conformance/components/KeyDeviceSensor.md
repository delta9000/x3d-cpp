# KeyDeviceSensor — conformance

_Generated. Levels 1,2 · 2 nodes · profiles: Interactive, Immersive, Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| KeySensor | 1 | ✓ | — | ◑ | KDS-1, KDS-10, KDS-2, KDS-3, KDS-4, KDS-5, KDS-6, KEYSENSOR-ENABLE-ACTIVATES, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DKeyDeviceSensorNode, X3DSensorNode |
| StringSensor | 2 | ✓ | — | ◑ | AUD-KDS-1, AUD-KDS-2, KDS-1, KDS-10, KDS-6, KDS-7, KDS-8, KDS-9, KEYSENSOR-ENABLE-ACTIVATES, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DKeyDeviceSensorNode, X3DSensorNode |

## Findings

- **KDS-1** [critical/CLOSED] — §21.4.1, 21.4.2: No System drives KeySensor/StringSensor — all output events permanently silent (KeyState seam only feeds NavigationSystem).
  - Closed by KeyDeviceSensorSystem (runtime/events/KeyDeviceSensorSystem.hpp), which reads key events with their characters from the execution context.
- **KDS-2** [critical/CLOSED] — §21.4.1: keyPress/keyRelease must carry a single UTF-8 character; KeyState stores only opaque int key codes (no char value).
  - Extend KeyState with a pressed-character channel (consumer supplies, like PointerState).
- **KDS-5** [critical/CLOSED] — §21.4.1: KeySensor isActive per-keystroke lifecycle (TRUE on key-down, FALSE on key-up) not driven.
- **KDS-7** [critical/CLOSED] — §21.4.2: StringSensor enteredText accumulator (append char per key, emit running text) unimplemented.
- **KDS-8** [critical/CLOSED] — §21.4.2: StringSensor finalText emission on the termination (Enter) key + accumulator reset unimplemented.
- **KDS-9** [critical/CLOSED] — §21.4.2: StringSensor isActive (TRUE on first char, FALSE on finalText) lifecycle unimplemented.
- **KDS-3** [major/CLOSED] — §21.4.1: actionKeyPress/actionKeyRelease (HOME/END/PGUP/PGDN/arrows/F1-F12) integer values (Table 21.2) not emitted.
- **KDS-4** [major/CLOSED] — §21.4.1: shiftKey/controlKey/altKey TRUE-on-press / FALSE-on-release modifier events not emitted.
- **KDS-10** [major/CLOSED] — §21.2: The keyboard input seam must serve BOTH NavigationSystem and the key-device sensors; currently KeyState is nav-only.
  - Shared seam extension underpinning KDS-1..9.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **KDS-6** [minor/CLOSED] — §21.2: Key-device exclusive-focus arbitration — enabling one sensor must send enabled=FALSE to the others — unimplemented.
  - Enabling a KeySensor/StringSensor sends enabled FALSE to every other enabled key device sensor (§21.2 'only one key device sensor may be active at a time'), via a field-write listener (events_misc_test).
- **AUD-KDS-1** [minor/CLOSED] — §21.4.2: Deletion removes one UTF-8 byte instead of one character.
  - StringSensor deletion removes all bytes of the final UTF-8 character. Covered by 'StringSensor deletion removes one UTF-8 character'.
- **AUD-KDS-2** [minor/CLOSED] — §21.4.2: enteredText is not cleared after finalText is generated.
  - StringSensor clears the stored enteredText output field after posting finalText without posting an enteredText event. Covered by 'StringSensor enteredText field resets silently at termination'.
- **KEYSENSOR-ENABLE-ACTIVATES** [minor/FIXED] — §21.2: Enabling a key device sensor did not set isActive TRUE; 21.2 says enabling causes isActive to be set TRUE, before any key is typed.
  - KeyDeviceSensorSystem's enabled listener posts isActive TRUE on the enabled sensor and FALSE on one that loses enabled while active. Tests: tests/scenes/KeyDeviceSensor/enabling-activates-before-typing.

