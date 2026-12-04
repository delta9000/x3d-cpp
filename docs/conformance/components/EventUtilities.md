# EventUtilities — conformance

_Generated. Levels 1 · 7 nodes · profiles: Interactive, Immersive, Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| BooleanFilter | 1 | ✓ | — | ? | EUF-1, EUF-4, EUF-5, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |
| BooleanSequencer | 1 | ✓ | — | ? | AUD-SEQ-1, IACC-3, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, SEQ-1, SEQ-2, SEQ-3, SEQ-4, SEQ-5, SEQ-7, SEQ-8 | X3DChildNode, X3DSequencerNode |
| BooleanToggle | 1 | ✓ | — | ? | EUF-2, EUF-5, IACC-2, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |
| BooleanTrigger | 1 | ✓ | — | ? | META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, TRIG-1, TRIG-6, V41-BOOLEANTRIGGER-FALSE | X3DChildNode, X3DTriggerNode |
| IntegerSequencer | 1 | ✓ | — | ? | AUD-SEQ-1, IACC-3, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, SEQ-1, SEQ-2, SEQ-3, SEQ-4, SEQ-5, SEQ-7, SEQ-8 | X3DChildNode, X3DSequencerNode |
| IntegerTrigger | 1 | ✓ | — | ? | LIFE-STRUCTURAL-DETACH, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, READ-NUMERIC-LEXEMES, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, TRIG-2, TRIG-4, TRIG-6 | X3DChildNode, X3DTriggerNode |
| TimeTrigger | 1 | ✓ | — | ? | META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, TRIG-3, TRIG-5, TRIG-6 | X3DChildNode, X3DTriggerNode |

## Findings

- **TRIG-1** [critical/CLOSED] — §30.4.4: BooleanTrigger never emits triggerTrue=TRUE on set_triggerTime — handler is the empty default (no System).
  - set_triggerTimeHandler is never wired; every ROUTE into set_triggerTime is dropped.
- **TRIG-2** [critical/CLOSED] — §30.4.6: IntegerTrigger never emits triggerValue=integerKey on set_boolean=TRUE (and never applies the TRUE-only filter) — no System.
- **TRIG-3** [critical/CLOSED] — §30.4.7: TimeTrigger never emits triggerTime on set_boolean (any value) — no System.
- **TRIG-6** [critical/CLOSED] — §30.2.3: No production wiring for trigger nodes — X3DSceneBridge has attachInterpolators/attachViewDependent but no attachTriggers.
  - Closure shape mirrors attachInterpolators — a TriggerSystem + scene-walk attach.
- **SEQ-1** [critical/CLOSED] — §30.2.4, 30.3.1: set_fraction never produces value_changed — no SequencerSystem; handler slots unwired.
- **SEQ-2** [critical/CLOSED] — §30.2.4: Stepwise selection f(t) (largest key ≤ t, boundary-clamp, NO interpolation) is unimplemented.
  - Distinct from interpolators — sequencers select, never blend. Mirror InterpolatorSystem's key lookup minus the lerp.
- **SEQ-3** [critical/CLOSED] — §30.3.1: next(TRUE) must advance the current index (+1, wrap) and fire value_changed — unimplemented.
- **SEQ-4** [critical/CLOSED] — §30.3.1: previous(TRUE) must step the current index (−1, wrap) and fire value_changed — unimplemented.
- **SEQ-5** [critical/CLOSED] — §30.3.1: next/previous index wrap-around (last→0, 0→last) unimplemented.
- **EUF-1** [critical/CLOSED] — §30.4.1: BooleanFilter routes nothing — on set_boolean it must emit inputTrue/inputFalse (by value) + always inputNegate; no System.
- **EUF-2** [critical/CLOSED] — §30.4.3: BooleanToggle never toggles — on set_boolean=TRUE it must flip and emit toggle_changed; FALSE is a no-op. No System.
- **NATIVE-CALLBACK-RETIREMENT** [critical/FIXED] — §4.4.3 (execution-context integration lifetime): Native runtime callbacks retained by nodes are revoked before their activation or behavior state is destroyed.
  - runtime_callback_retirement_test.cpp: Native callback leases retire before owner state and reject retained callbacks after retirement.
- **LIFE-STRUCTURAL-DETACH** [major/FIXED] — §ISO/IEC 19775-1 §4.4.3, §10.2.1: Structural field writes detach unreachable systems before releasing nodes and attach newly reachable subtrees.
  - Shared nodes remain attached through their other parents. Cascade and direct writes retain replaced node values through lifecycle reconciliation, using the same subtree collector as Inline retirement. System detach waits for active cascade callbacks to return; retained nodes keep their author fields for reattachment. Tests: x3d_structural_lifetime and runtime_callback_retirement_test.cpp structural Script cases.
- **TRIG-4** [major/CLOSED] — §30.4.6: IntegerTrigger integerKey inputOutput write does not emit integerKey_changed / triggerValue_changed.
  - Writing integerKey (even to the same value) now also emits triggerValue with that value, per the §30.4.6 text; integerKey_changed already came from the inputOutput fan-out (events_misc_test).
- **SEQ-7** [major/CLOSED] — §30.2.4: Duplicate-key tie-break (lowest index wins) + steady-fraction re-emit semantics unimplemented.
- **SEQ-8** [major/CLOSED] — §30.3.1: Internal fraction/index state (seed from key[0], updated by next/previous) not maintained.
- **EUF-4** [major/CLOSED] — §30.4.1: BooleanFilter must emit exactly one of inputTrue/inputFalse per event (not both) plus inputNegate — selection logic absent.
- **EUF-5** [major/CLOSED] — §30.4.1, 30.4.3: No production wiring for the event-filter/toggle nodes (no attach for BooleanFilter/BooleanToggle).
- **READ-NUMERIC-LEXEMES** [major/FIXED] — §ISO/IEC 19776-1 5.5, 5.6, 5.8; ISO/IEC 19776-2 5.5, 5.6, 5.8, A.4: Numeric field readers accept leading plus signs and signed hexadecimal integers.
  - FieldValueIO accepts optional leading plus signs for floats, doubles, and integers, and 0x/0X integer prefixes with either sign. XML and Classic reader tests in codec_conformance_test.cpp cover scalar and vector fields, MFInt32, and signed integer boundaries. Malformed and out-of-range values retain the zero fallback. ISO/IEC 19776-5 5.8 specifies decimal JSON integers; JSON numeric tokenization is unchanged.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **TRIG-5** [minor/CLOSED] — §30.4.7: TimeTrigger must fire on FALSE as well as TRUE (boolean value ignored) — relevant once TRIG-3 is implemented.
- **AUD-SEQ-1** [minor/CLOSED] — §30.2.4: With a duplicated final key, the sequencer returns the last keyValue instead of the first.
  - The final-key clamp walks backward over equal final keys, including for fractions beyond the key range. Regression: integer_sequencer_duplicate_last_key_uses_first_value.
- **IACC-2** [minor/FIXED] — §30.4.3: Two TRUE set_boolean events in one cascade both computed the toggle from the same stored value.
  - event_utility_output_admission_test.cpp: BooleanToggle applies every true input and publishes the final admitted state.
- **IACC-3** [minor/FIXED] — §30.2.4: Sequencers emitted value_changed for every set_fraction, not once per key interval.
  - event_utility_output_admission_test.cpp: Sequencers emit once per selected key interval until input stepping or key edits reset it.
- **V41-BOOLEANTRIGGER-FALSE** [minor/FIXED] — §ISO/IEC 19775-1 v4.1 CD 30.4.4 BooleanTrigger (Mantis 1550): The 4.1 draft adds BooleanTrigger.triggerFalse, which the 2026-11-08 UOM does not declare yet.
  - Added as a cited FIELD_ADDITIONS record; BooleanTriggerSystem sends triggerFalse FALSE with triggerTrue on every set_triggerTime. Tests: x3d_events_tests event_utility_test.

