from pathlib import Path

import pytest

from pumpomat_sil import CommandError, EngineError, Session


# Precondition
#   A fresh simulator starts at time zero.
# Execution
#   Boot twice, step one controller loop, advance by 17 then 3 microseconds, reset and boot
#   again.
# Expected result
#   Repeated boot leaves the state unchanged. The step adds one loop, time advances exactly 20
#   microseconds and reset reproduces the first boot.
def test_repeatable_clock(sil: Session):
    assert "advance" in sil.commands
    assert sil.status().time_us == 0
    boot = sil.boot()
    assert boot == sil.status() == sil.boot()
    assert sil.step().loops == boot.loops + 1
    before = sil.status()
    assert sil.advance_us(17).time_us == before.time_us + 17
    assert sil.advance(0.000003).time_us == before.time_us + 20
    assert sil.reset().time_us == 0
    assert sil.boot() == boot


# Precondition
#   Start with an unbooted board and a 300 L tank.
# Execution
#   Request water before startup. After boot try a 301 L initial volume and invalid time
#   steps. Start a valid dose and request another while busy.
# Expected result
#   Each invalid command reports its cause without disrupting the running state. The
#   overlapping dose is refused.
def test_command_failure_preserves_state(sil: Session):
    with pytest.raises(CommandError, match="water at 0 us") as failure:
        sil.water(2)
    assert failure.value.code == "not_ready"
    sil.boot()
    before = sil.advance(0.1)
    with pytest.raises(CommandError, match="initialL") as failure:
        sil.reset(initial_l=301)
    assert failure.value.code == "invalid_argument"
    assert failure.value.command == "reset"
    assert failure.value.time_us == before.time_us
    with pytest.raises(CommandError, match="advance"):
        sil.advance(0)
    with pytest.raises(ValueError, match="finite"):
        sil.advance(float("nan"))
    assert sil.status() == before
    sil.water(2)
    with pytest.raises(CommandError, match="rejected"):
        sil.water(2)


# Precondition
#   Two simulators are open. The second has 12 L in its tank.
# Execution
#   Boot only the first simulator. Check the second, close it twice and try to read it again.
# Expected result
#   The second remains at time zero with 12 L until closed. Reading it then fails while the
#   first controller remains ready.
def test_independent_sessions(sil: Session, pytestconfig):
    with Session(pytestconfig.getoption("--engine")) as other:
        other.reset(initial_l=12)
        sil.boot()
        assert other.status().time_us == 0
        assert other.status().water.volumeL == 12
    other.close()
    with pytest.raises(EngineError, match="closed"):
        other.status()
    assert sil.status().firmware.ready


# Precondition
#   The chosen simulator executable does not exist.
# Execution
#   Try to start a session with that path.
# Expected result
#   Startup fails with a message identifying the PUMPOMAT_ENGINE configuration option.
def test_missing_executable():
    with pytest.raises(EngineError, match="PUMPOMAT_ENGINE"):
        Session(Path(__file__).with_name("missing_engine.exe"))
