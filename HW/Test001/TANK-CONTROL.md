# Tank controls, revision N

J2 is one four-way 2.54 mm screw terminal. Connect the low float across pins 1 (+24 V) and 2 (pump return). Connect the high float across pins 3 (+24 V) and 4 (valve return). Pins 1 and 3 share the fused supply. Each return carries its own coil current plus the sensing current. The low float opens at empty and the high float opens at full.

J4 is the four-way 2.54 mm coil screw terminal. Connect the Finder 24 V relay coil across pins 1 (+ from low float) and 2 (- to pump MOSFET), and the 24 V, 6.3 W normally closed valve coil across pins 3 (+ from high float) and 4 (- to valve MOSFET). Each pair has a dedicated SS110 and SMAJ12A clamp with cathodes joined. Keep the coil wiring short.

U20 combines CMD and ARMED on the 3.3 V side. A low NAND output turns on the PNP and the optocoupler LED. The optocoupler drives a single 100 V MOSFET, with a 12 V gate clamp and 10 kOhm pull-down to field ground. The other two NAND gates invert the commands for the independent U15 latches.

GPIO17/19 command pump/valve. GPIO34/35 read the corresponding safe float states. GPIO13/14 re-arm pump/valve. Following a trip, command OFF, allow at least 50 ms for a stable healthy float and supplies, then issue a fresh rising re-arm pulse (at least 1 ms) before commanding ON. The hardware suppresses re-arm with CMD high. An open float cuts coil supply immediately. Latch recognition additionally requires the filtered input to register the opening. A shorted output MOSFET permits re-energization when the float recloses.

ERC passes. Netlist checks cover both float and coil connectors, sensing paths, clamp polarity, gate drive, command decoding and GPIO mappings. On the bench check trip and re-arm, rail loss, and the clamp voltage and release time of each real coil when opening either switch. The 230 V relay contacts and motor suppression are external. PCB layout and assembly placement are pending.

Revision H uses 3 kOhm / 0.5 W for each gate feed and the field monitor, and 3.9 kOhm / 0.5 W for each float. With 26.4 V and -1% tolerance, full-rail dissipation is at most 235 and 181 mW respectively. Check temperature derating and copper land pattern before fabrication.

GPIO5 LOW turns the TFT backlight on, HIGH turns it off. GPIO39 reads button 3, active LOW with external 10 kOhm pull-up and 100 nF filter. Use 20 ms software debounce.
