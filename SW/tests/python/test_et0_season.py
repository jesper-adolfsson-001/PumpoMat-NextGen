"""ET₀ 8. Replay identical local dates through both target modes."""
from datetime import datetime, time, timedelta, timezone

from pumpomat_sil import Session, weekly

START = datetime(2025, 4, 7, 5, tzinfo=timezone.utc)
DAY = timedelta(days=1)
# Daily ET₀ in hundredths for the seven days before each Monday.
# The rainy weeks come first so both tanks see identical high-float events.
BLOCKS = [("rainy", 89, 100)] * 6 + [("cool", 50, 56)] * 6 + [
    ("hot", 200, 160)] * 6 + [("offline", 150, 100)] * 4 + [("recovery", 75, 84)] * 4


def replay(sil, automatic):
    plan = weekly(days=["Mon"], start=time(5), mm=5)
    plan.update(forecast_enabled=True, et0_automatic=automatic, et0_factor_percent=80,
                et0_maximum10=80, water_area10=200, collect_area10=200,
                rain_pump_l=20, usable_ml=3570000)
    sil.reset(clock=START-timedelta(minutes=10), zone="UTC", initial_l=3500,
              physics=dict(capacity_l=4000, low_l=30, high_l=3600, pump_lpm=600),
              settings=plan)
    # Extend the last profile to close the final Sunday before the next start.
    samples = [depth for _, depth, _ in BLOCKS + BLOCKS[-1:] for _ in range(7)]
    sil.et0([(START.date()+DAY*(i-7), depth/100) for i, depth in enumerate(samples)])
    sil.forecast([])
    sil.boot()
    delivered = saved = demand = 0
    commands = {}
    for day in range(7*len(BLOCKS)+1):
        phase, depth, auto_l = BLOCKS[min(day//7, len(BLOCKS)-1)]
        due = START + day*DAY
        sil.forecast(online=phase != "offline", refresh=False)
        sil.set_clock(due-timedelta(minutes=10))
        state = sil.advance(.2)
        if day % 7 or day == 7*len(BLOCKS):
            continue
        weather = state.weather
        source = "fallback" if phase == "offline" else "calculated"
        assert weather.et0Source == (source if automatic else "manual")
        assert weather.et0Capped == (automatic and phase == "hot")
        nominal = auto_l if automatic else 100
        assert weather.et0Target10 == nominal//2
        if automatic and phase != "offline":
            assert weather.et0Total100 == 7*depth
        if phase == "rainy":
            # Drive the physical high float and wait for one measured discharge.
            sil.rain(600)
            sil.advance((3600-state.water.volumeL)/10+.1)
            sil.rain(0)
            state = sil.advance(10)
            assert not state.firmware.draining
            assert abs(state.firmware.rainCreditMl-40000) < 60
        request = nominal - (40 if phase == "rainy" else 0)
        sil.set_clock(due-timedelta(seconds=10))
        preview = sil.advance(.2).firmware
        assert preview.nextNominalLitres == nominal and preview.nextLitres == request
        sil.set_clock(due)
        assert sil.advance(.2).firmware.requestedLitres == request
        end = sil.advance(24)
        assert not end.firmware.manualBusy
        record = sil.nvm()
        claim = record.last
        assert claim.outcome == "done" and claim.nominal_l == nominal
        assert claim.day == int(due.timestamp())//86400 and record.debt_ul == 0
        assert request*1000 <= claim.delivered_ml < request*1000+60
        week = sil.stats("week", demand_ml=nominal*1000, scheduled_ml=claim.delivered_ml,
                         manual_ml=0, active_days=1)
        assert abs(week["saved_ml"] - (nominal-request)*1000) < 60
        assert week["collected_ml"] == week["pump_out_ml"]
        assert abs(week["saved_ml"]-2*week["pump_out_ml"]) <= 2
        commands[phase] = commands.get(phase, 0) + request
        delivered += claim.delivered_ml
        saved += week["saved_ml"]
        demand += nominal*1000

    # The first offline morning misses yesterday. Reconnection recovers the
    # preceding seven dates, including the last offline day. 22 dates remain gaps.
    monitored = 7*len(BLOCKS)
    first_missing = 18*7-1
    first_recovered = 22*7-7
    observed = [d for d in range(monitored) if not first_missing <= d < first_recovered]
    assert len(observed) == 160
    sil.stats("week", on=(START+20*7*DAY).date(), et0_days=0, reference_days=7)
    # These are the seven 0.75 mm days feeding the first recovery Monday.
    sil.stats("week", on=(START+21*7*DAY).date(), et0_days=7, et0_um=4200)
    year = sil.stats("year", reference_days=monitored+1, et0_days=len(observed),
                     target_modes=2 if automatic else 1, manual_target_um=26*5000+715,
                     et0_um=sum(samples[d+7]*8 for d in observed),
                     scheduled_ml=delivered, saved_ml=saved, demand_ml=demand,
                     manual_ml=0, active_days=26, tap_fill_ml=0)
    assert year["lawn_um"] == year["scheduled_um"] + year["collected_um"] + year["pump_out_um"]
    assert abs(year["saved_ml"]-240000) < 360
    return commands, year


# Precondition
#   A 20 m² lawn has a 5 mm Monday schedule, 80% factor and an 8 mm ceiling.
# Execution
#   Replay 26 weeks of rain, cool weather, heat, lost connectivity and recovery.
# Expected result
#   Preview and delivery agree. Only measured rain counts as savings. Both
#   modes retain the same reference history through the four-week outage.
def test_et0_season(sil: Session):
    fixed, manual = replay(sil, False)
    adjusted, automatic = replay(sil, True)
    assert fixed == dict(rainy=360, cool=600, hot=600, offline=400, recovery=400)
    assert adjusted == dict(rainy=360, cool=336, hot=960, offline=400, recovery=336)
    for field in ("et0_um", "manual_target_um", "pump_out_ml", "saved_ml", "collected_ml"):
        assert manual[field] == automatic[field]
    assert abs(automatic["scheduled_ml"]-manual["scheduled_ml"]-32000) < 26*60
