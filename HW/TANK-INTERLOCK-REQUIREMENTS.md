# Tank control hardware latch requirements

These requirements describe the revision F design from 2026-09-21, which used independent series MOSFETs for command and permission switching. See [revision N tank controls](Test001/TANK-CONTROL.md) for the current circuit. It combines command and permission in logic and puts each float contact in series with its coil. The external Finder relay remains unchanged.

## Confirmed loads and interfaces

- Valve: normally closed, non-latching, 24 V DC, 6.3 W (262.5 mA nominal).
- Pump control: external Finder 66.82.9.024.0000 relay, 24 V DC coil (approximately 70.5 mA per supplied datasheet). Mains contacts, motor wiring and AC suppression remain external.
- Two independent 24 V float sensing loops. Configure the low float closed with sufficient water, and the high float closed below the full level. An open circuit removes the corresponding permission.
- ESP32 reads both float states independently of its actuator commands.
- Prefer JLCPCB Basic parts; use suitable Extended components when necessary. Revision F assigns parts and footprints to the added electronics; J2–J5 connector selections remain pending.

## User-requested latched shutdown

Provide an independent hardware run-permission latch for each actuator. A low-level trip clears pump permission; a high-level trip clears valve permission. Opening a float loop must override both the MCU command and a simultaneous re-arm request. Restoring the float loop alone must not restore permission.

Power-up and brownout must leave both channels disarmed. Monitor the relevant logic and field supplies: loss and restoration of 24 V must not silently restore permission while USB keeps the ESP32/logic supply alive.

Re-arm requires all of the following, enforced in hardware:

1. The corresponding float is in its permitted state and has settled.
2. The actuator command is LOW.
3. A new re-arm event occurs after the above conditions are met.

A held re-arm input must not cause a restart when a fault clears. A re-arm attempt during an unsafe state must be discarded, not queued. Re-arming only restores permission; a subsequent actuator command is needed to run. Avoid combinational clock gating that could turn a change in float state into a re-arm edge.

The permission controls a switching element in series with the actuator command switch, so clearing permission can remove coil power independently of the command switch. Provide coil suppression that operates when either switching element opens.

## Confirmed re-arm source

The user selected an ESP32-issued fresh re-arm pulse, accepted only when the corresponding float is safe. Use independent pump and valve re-arm inputs so one channel can be recovered without re-arming the other. External pull-downs must hold these inputs inactive during MCU boot/reset. Keep re-arm distinct from the normal actuator command.

Firmware sequence: command OFF, wait for the safe float state to settle, issue a fresh re-arm pulse, then issue an ON command if operation is required. Hardware must independently enforce safe float state and command OFF at re-arm; firmware sequencing alone is insufficient. A re-arm GPIO stuck HIGH or LOW cannot clear a later trip. A crashed actuator command stuck HIGH prevents re-arm even if a re-arm transition occurs.

## MCU crash coverage

The latch prevents automatic restart after a float trip even if an actuator GPIO remains HIGH. It does not detect an MCU crash while both float loops remain healthy. A separate external watchdog could clear both permissions when a software-serviced heartbeat stops; this is a recommendation, not an approved addition yet. An autonomously generated PWM heartbeat must not be treated as evidence that the control task is running.

No single-fault safety rating is claimed. Shorted float wiring, welded permission contacts and faults in the latch itself require additional measures if they must be detected or tolerated.

## Verification required before release

Verify power-up and both supply brownouts; each float trip with command HIGH; restoration with command stuck HIGH; re-arm held during a trip; re-arm attempted while unsafe; simultaneous trip and re-arm; command LOW followed by a fresh valid re-arm and command. Check component startup behaviour and asynchronous timing from the selected devices' datasheets, plus coil release time and suppression energy on the actual loads.

References informing architecture (not a finalized component selection):
- TI SN74HC74 dual edge-triggered flip-flop with asynchronous clear: https://www.ti.com/product/SN74HC74
- TI external watchdog overview: https://www.ti.com/product-category/power-management/supervisor-reset-ics/reset-watchdog/overview.html
