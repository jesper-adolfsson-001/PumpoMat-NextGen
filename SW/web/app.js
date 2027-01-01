'use strict';

const $ = selector => document.querySelector(selector);
const key = $('#key');
const pairCode = location.hash.startsWith('#pair=') ? location.hash.slice(6) : '';
if (pairCode) history.replaceState(null,'',location.pathname + '#home');
const remembered = 'sprinkl.session.v2';
function forget(value) {
  try {
    if (value && localStorage.getItem(remembered) === value) localStorage.removeItem(remembered);
  } catch { /* Browser storage is optional. */ }
}
const connect = $('button[type=submit]');
const nav = $('nav');
const pages = [...nav.querySelectorAll('a')];
let session, timer, lastRead, snapshot;

// Write requests never use the poll retry path. A lost response may mean the
// command ran, so only a fresh controller snapshot can unlock another dose.
const dialog = $('#waterDialog');
const litres = $('#litres');
let draft;

function notify(text = '', problem = false) {
  $('#notice').textContent = text;
  $('#notice').hidden = !text;
  $('#notice').dataset.problem = problem;
}

async function command(client, action, id) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 6000);
  try {
    const headers = {'X-PumpoMat-Key': client.key};
    if (id) headers['X-PumpoMat-Request'] = id;
    const response = await fetch('/api/v1/watering/' + action, {
      method:'POST', headers, signal:controller.signal, credentials:'omit', redirect:'error', cache:'no-store'
    });
    if (response.status === 403) throw new AccessError('Access denied. Sign in again.');
    if (response.status === 409) throw new AccessError('Review expired or controller busy. Check the current status.');
    if (response.status === 400) throw new AccessError('Invalid watering amount.');
    if (response.status === 503) throw new AccessError('Controller unavailable or paused. Check the simulator.');
    if (!response.ok) throw new Error();
    return await response.json();
  } finally {
    clearTimeout(timeout);
  }
}

function cancelReview() {
  const old = draft;
  draft = null;
  dialog.close();
  if (old?.id) command(old.client, 'cancel', old.id).catch(() => {});
}

function canStart() {
  return session?.watering && !session.action && !session.reconcile && snapshot?.ready &&
    snapshot.manualAllowed && !snapshot.manualBusy && !snapshot.home.waterPending &&
    snapshot.home.manualMax > 0 && $('#warning').hidden && !document.hidden && Date.now() - lastRead < 6000;
}

function showWater() {
  if (!session || !snapshot) return;
  const s = snapshot, c = session;
  const pending = s.home.waterPending || c.action === 'start' || c.reconcile === 'start';
  const busy = s.manualBusy || s.draining || pending;
  $('#access').textContent = c.watering ? 'Operator' : 'Read only';
  $('#waterNow').hidden = !c.watering || !$('#dashboard').classList.contains('overview') || !!busy;
  $('#waterNow').disabled = !canStart();
  $('#waterHint').hidden = $('#waterNow').hidden || canStart() || !$('#warning').hidden;
  $('#waterHint').textContent = !s.ready ? 'Waiting for controller' :
    !s.home.manualMax ? 'Check timing and run limit' : 'Check interlocks and return to Home on the controller.';
  if (draft && (!canStart() || draft.timed !== !s.outletEnabled || draft.max !== s.home.manualMax ||
      draft.timing !== s.drainMsPerL || Date.now() >= draft.expires)) {
    cancelReview();
    notify('Review closed. Check the controller and review again before starting.', true);
  }
  if (draft?.id) $('#deadline').textContent = 'Confirm within ' + Math.ceil((draft.expires - Date.now()) / 1000) + ' s';
  $('#job').hidden = !busy;
  $('#stop').hidden = !c.watering;
  $('#stop').disabled = c.action === 'stop';
  if (!busy) return;
  $('#jobKind').textContent = s.draining ? 'Automatic' : s.weeklyJob && s.manualBusy ? 'Scheduled' : 'Manual';
  $('#jobState').textContent = s.draining ? 'Rain pump-out' : s.manualBusy ? s.manualStatus : 'Waiting for controller';
  const progress = $('#progress');
  progress.hidden = !s.manualBusy || !s.requestedLitres;
  progress.max = Math.max(1, s.requestedLitres * 1000);
  progress.value = s.deliveredMl;
  $('#delivery').textContent = progress.hidden ? '' :
    (s.jobTimed ? 'Estimated ' : '') + (s.deliveredMl / 1000).toFixed(1) + ' of ' + s.requestedLitres + ' L';
}

function reconcile(client, s) {
  if (client.action || s.home.waterPending) return;
  const wasBusy = client.wasBusy;
  client.wasBusy = s.manualBusy;
  if (client.reconcile === 'start') {
    if (s.manualBusy) notify();
    else notify('No active dose reported. Check the controller before trying again.', true);
  } else if (client.reconcile === 'stop' && !s.manualBusy && !s.draining) {
    notify('Controller reports no active watering.');
  }
  client.reconcile = null;
  if (wasBusy && !s.manualBusy) {
    const result = s.manualStatus + ' · ' + (s.jobTimed ? 'Estimated ' : '') +
      (s.deliveredMl / 1000).toFixed(1) + ' of ' + s.requestedLitres + ' L';
    notify(result, !['Stopped by user','Target reached','Timer finished'].includes(s.manualStatus));
  }
}

function editDose() {
  if (!draft) return;
  const amount = Number(litres.value);
  const valid = /^[1-9][0-9]*$/.test(litres.value) && amount <= draft.max;
  $('#review').disabled = !valid || draft.waiting;
  $('#minus').disabled = draft.waiting || amount <= 1;
  $('#plus').disabled = draft.waiting || amount >= draft.max;
  $('#waterError').textContent = valid ? '' : 'Enter a whole number from 1 to ' + draft.max + '.';
  $('#method').dataset.timed = draft.timed;
  $('#method').textContent = draft.timed ? 'Outlet meter off. Delivery is estimated by pump time.' +
    (valid ? ' About ' + Math.ceil(amount * draft.timing / 1000) + ' s of pumping.' : '') :
    'The outlet meter measures delivery. Manual watering uses no rain credit.';
}

$('#waterNow').onclick = () => {
  if (!canStart()) return;
  notify();
  const h = snapshot.home;
  draft = {client:session, timed:!snapshot.outletEnabled, max:h.manualMax, timing:snapshot.drainMsPerL};
  $('#waterMode').textContent = draft.timed ? 'Timed watering' : 'Metered watering';
  $('#waterTitle').textContent = 'Water now';
  $('#range').textContent = '1–' + draft.max + ' L per run';
  $('#editor').hidden = $('#review').hidden = litres.disabled = false;
  $('#confirmation').hidden = $('#start').hidden = true;
  litres.max = draft.max;
  litres.value = Math.min(draft.max, Math.max(1, h.manualDefault));
  editDose();
  dialog.showModal();
  litres.select();
};
litres.oninput = editDose;
$('#minus').onclick = () => { litres.stepDown(); editDose(); };
$('#plus').onclick = () => { litres.stepUp(); editDose(); };
$('#cancel').onclick = cancelReview;
dialog.oncancel = event => { event.preventDefault(); cancelReview(); };

$('#review').onclick = async () => {
  if (!draft || draft.waiting || !canStart() || $('#review').disabled) return;
  const current = draft;
  const amount = Number(litres.value);
  const sent = Date.now();
  current.waiting = litres.disabled = true;
  editDose();
  try {
    const result = await command(current.client, 'review/' + (current.timed ? 'timed/' : 'metered/') + amount);
    if (draft !== current) {
      command(current.client, 'cancel', result.id).catch(() => {});
      return;
    }
    if (!result.id || result.litres !== amount || result.timed !== current.timed || result.expiresMs !== 30000)
      throw new Error();
    current.id = result.id;
    current.expires = sent + result.expiresMs;
    $('#editor').hidden = $('#review').hidden = true;
    $('#confirmation').hidden = $('#start').hidden = false;
    $('#waterTitle').textContent = 'Confirm watering';
    $('#reviewDose').textContent = amount + ' L';
    $('#cancel').focus();
    showWater();
  } catch (error) {
    if (draft !== current) return;
    cancelReview();
    notify(error instanceof AccessError ? error.message : 'Review failed. No start was sent.', true);
  }
};

async function sendAction(action, id) {
  const client = session;
  if (!client || client.action === 'stop') return;
  client.action = action;
  client.reconcile = action;
  client.sequence++;
  notify(action === 'stop' ? 'STOP requested. Waiting for the controller.' : 'Start requested. Waiting for the controller.');
  showWater();
  try {
    await command(client, action, id);
  } catch (error) {
    if (session !== client || client.action !== action) return;
    const denied = error instanceof AccessError;
    if (denied) client.reconcile = null;
    notify(denied ? error.message : 'No confirmation. Check the controller. The command will not be repeated.', true);
  } finally {
    if (session === client && client.action === action) {
      client.action = null;
      client.sequence++;
      showWater();
      if (!client.request) poll(client);
    }
  }
}

$('#start').onclick = () => {
  if (!draft?.id || !canStart() || Date.now() >= draft.expires) return showWater();
  const id = draft.id;
  draft = null;
  dialog.close();
  sendAction('start', id);
};
$('#stop').onclick = () => sendAction('stop');

function badge(label, mode = '') {
  $('#state').textContent = label;
  $('#state').dataset.mode = mode;
}

function reset(message = '') {
  cancelReview();
  notify();
  clearTimeout(timer);
  session?.request?.abort();
  closePlan();
  plan.reset();
  clearWeather();
  resetHistory();
  clearSetup();
  resetFirmware();
  $('#passwordForm').reset();
  $('#accessPanel').open = false;
  $('#passwordMessage').textContent = '';
  $('#remember').checked = false;
  session = snapshot = lastRead = null;
  nav.hidden = $('#dashboard').hidden = true;
  $('#login').hidden = false;
  $('#readings').replaceChildren();
  $('#clock').textContent = '';
  for (const node of document.querySelectorAll('#home [id]:not(svg *)')) node.replaceChildren();
  $('#level').setAttribute('visibility','hidden');
  $('#level').removeAttribute('transform');
  $('#summary').textContent = '';
  key.value = '';
  key.type = 'password';
  $('#show').setAttribute('aria-pressed', 'false');
  $('#slash').toggleAttribute('hidden', true);
  key.disabled = connect.disabled = false;
  $('#error').textContent = receipt && !session && (!message || message.startsWith('Session rejected')) ?
    'Controller restarted or disconnected. Sign in to check the firmware result.' : message;
  $('#age').textContent = '';
  badge('Disconnected');
}

const time = minute => [Math.floor(minute / 60), minute % 60].map(n => String(n).padStart(2,'0')).join(':');
const dayLabel = new Intl.DateTimeFormat('en-GB', {weekday:'short', day:'numeric', month:'short', timeZone:'UTC'});
const alertText = {
  W01:'No inlet flow', W02:'Full past target', W03:'Low float stopped pump', W04:'Test timed out',
  W05:'Flow with valve off', W06:'Flow with pump off', W07:'Clock unavailable',
  W08:'Weekly watering skipped', W09:'Possible overflow', E01:'24 V low or off',
  E02:'Float conflict', E03:'No outlet flow', E04:'Full float timeout', E05:'Settings save failed',
  E06:'Rain start failed', E07:'Watering time limit', E08:'Calibration failed', E09:'Flow after stop',
  E10:'Refill limit reached', E11:'Fill timeout', E12:'Drain timeout', E13:'Fill volume limit',
  E14:'Drain volume limit', E15:'Rain pump time limit'
};
const unavailable = {off:'Off', clock:'No clock', missing:'Waiting', stale:'Stale',
                     incomplete:'Incomplete', invalid:'Unavailable'};

function value(id, reading, unit = '') {
  const node = $(id);
  node.textContent = reading;
  if (unit) {
    const suffix = document.createElement('span');
    suffix.textContent = ' ' + unit;
    node.append(suffix);
  }
}

function flow(id, rate, output, active, label, measured, fault) {
  value(id, fault ? 'No signal' : (measured ? '' : '≈ ') + (rate / 10).toFixed(1), fault ? '' : 'L/min');
  const command = $(output);
  command.dataset.active = !!active;
  command.dataset.fault = !!fault;
  command.textContent = label + (fault ? ' · Check meter' : measured ? '' : ' · Timed');
}

function renderHome(s) {
  const h = s.home;
  // As on the TFT, the high contact opens when wet and the low contact closes.
  const valid = s.field && !s.floatConflict && (s.lowClosed || s.highClosed);
  const state = wet => !valid ? 'unavailable' : wet ? 'wet' : 'dry';
  const high = state(!s.highClosed), low = state(s.lowClosed);
  $('#highFloat').dataset.state = high;
  $('#lowFloat').dataset.state = low;
  $('#floatStatus').textContent = 'High float ' + high + ', low float ' + low;
  const known = valid && s.tankPercent >= 0;
  const pct = s.tankPercent;
  // The unknown wedge is a symbol, never a half-full estimate.
  const level = $('#level');
  if (known) level.setAttribute('transform', 'translate(0 ' + (142 - pct * 1.16) + ')');
  level.setAttribute('visibility', known && pct ? 'visible' : 'hidden');
  level.classList.toggle('partial', known && pct > 0 && pct < 100);
  const between = low === 'wet' && high === 'dry';
  $('#uncertain').setAttribute('visibility', !known && between ? 'visible' : 'hidden');
  $('#unknownMark').setAttribute('visibility', known ? 'hidden' : 'visible');
  $('#inStream').classList.toggle('flowing', !!s.inletEnabled && !s.inletWarning && h.inletRate10 > 0);
  $('#outStream').classList.toggle('flowing', !!s.outletEnabled && !s.outletTrip && h.outletRate10 > 0);
  const inRange = !known && between;
  $('#tankPercent').classList.toggle('range', inRange);
  value('#tankPercent', known ? pct + '%' : inRange ? 'Between floats' : 'Unknown');
  const capacity = h.usableMl / 1000;
  $('#volume').textContent = inRange ? 'Low wet · High dry' : !known ? 'No reliable level' : !capacity ? 'Capacity unset' :
    '≈ ' + Number((capacity * pct / 100).toFixed(1)) + ' of ' + capacity + ' L';
  $('#reference').textContent = !known ? (s.floatConflict ? 'Float conflict' : !s.field ? 'Supply off' :
    s.inletWarning || s.outletTrip ? 'Check meters' : inRange ? 'Level updates at the next float.' : 'Waiting for a float') :
    !s.highClosed ? 'Full float' : !s.lowClosed ? 'Low float' : 'Estimated level';
  flow('#inRate', h.inletRate10, '#valve', s.valve, s.valve ? 'Valve open' : 'Valve closed',
       s.inletEnabled, s.inletWarning);
  flow('#outRate', h.outletRate10, '#pump', s.pump, s.pump ? 'Pump on' : 'Pump off',
       s.outletEnabled, s.outletTrip);
  value('#credit', (h.credit10 / 10).toFixed(1), 'mm');
  const ready = h.forecastState === 'ready';
  const rain = h.forecastUm && h.forecastUm < 50 ? '<0.1' : (Math.round(h.forecastUm / 100) / 10).toFixed(1);
  value('#forecast', ready ? rain : unavailable[h.forecastState], ready ? 'mm' : '');
  $('#horizon').textContent = !h.forecastHours ? 'Open-Meteo' :
    (ready ? 'Qualifying · ' : 'Next ') + h.forecastHours + ' h';

  const hasLast = Number.isInteger(h.lastDay) && h.lastDay > 0 && h.lastDay <= 100000000;
  const delivered = hasLast && ['Delivered','Estimated'].includes(h.lastOutcome);
  value('#lastWhen', hasLast ? dayLabel.format(h.lastDay * 86400000) + ' · ' + time(h.lastMinute) : 'No history yet');
  const lastDepth = h.lastMl && !h.lastDepth100 ? '<0.01' : h.lastDepth100 / 100;
  value('#lastAmount', !hasLast ? '' : delivered ? Math.round(h.lastMl / 1000) + ' L · ' + lastDepth + ' mm' :
    h.lastOutcome === 'Rain' ? 'Covered by rain' : h.lastOutcome);
  $('#lastReason').textContent = delivered ? h.lastOutcome : '';

  const scheduled = s.weeklyEnabled && s.nextDay && h.localMinute >= 0;
  const when = scheduled ? dayLabel.format(s.nextDay * 86400000) + ' · ' + time(s.nextMinute) :
    !s.weeklyEnabled ? 'Schedule off' : h.localMinute < 0 ? 'Waiting for clock' : 'Check schedule';
  value('#when', when);
  const deliver = scheduled && ['deliver','limited'].includes(s.nextOutcome);
  const depth = h.nextDepth100 ? h.nextDepth100 / 100 : '<0.01';
  value('#amount', deliver ? s.nextLitres + ' L · ' + depth + ' mm' : '');
  const reason = {covered:'Covered by rain', 'no-demand':'No demand', deferred:'Deferred', limited:'Run limit applied', deliver:'Planned dose'};
  $('#reason').textContent = scheduled ? reason[s.nextOutcome] || 'Check schedule' : '';

  const ids = s.activeAlerts.split(' ').filter(Boolean);
  const alerts = $('#alerts');
  alerts.hidden = !ids.length;
  alerts.dataset.error = ids.some(id => id.startsWith('E'));
  alerts.replaceChildren(...ids.map(id => {
    const line = document.createElement('div');
    line.textContent = id + ' · ' + (alertText[id] || 'Check controller');
    return line;
  }));
  if (!s.ready) return 'Controller starting up.';
  if (s.draining) return 'Rain pump-out in progress';
  if (s.manualBusy) return s.manualStatus + ' · ' + (s.deliveredMl / 1000).toFixed(1) + ' of ' + s.requestedLitres + ' L';
  if (s.calibrating) return 'Calibration in progress';
  return ids.length ? 'Check controller alerts' : 'Ready · No active alerts';
}

const planOutcome = {deliver:'Planned', limited:'Run limit applied', covered:'Covered by rain',
  'no-demand':'No demand', deferred:'Deferred', waiting:'Waiting for clock', off:'Schedule off', invalid:'Check settings'};

function render() {
  if (!snapshot) return;
  const s = snapshot;
  $('nav a[href="#weather"]').hidden = !session.weather;
  const link = pages.find(a => !a.hidden && a.hash === location.hash) || pages[0];
  for (const a of pages) {
    if (a === link) a.setAttribute('aria-current', 'page');
    else a.removeAttribute('aria-current');
  }
  const on = value => value ? 'On' : 'Off';
  const litres = ml => (ml / 1000).toLocaleString('en', {maximumFractionDigits: 3}) + ' L';
  const home = link.hash === '#home';
  $('#dashboard').classList.toggle('overview', home);
  $('#home').hidden = !home;
  showWater();
  const editing = link.hash === '#schedule' && session.schedule;
  $('#readings').hidden = home || editing;
  $('#scheduleEditor').hidden = !editing;
  $('#weatherLink').hidden = !session.weather;
  $('#weatherLink').textContent = '↗';
  const showHistory = link.hash === '#stats' && session.stats;
  $('#history').hidden = !showHistory;
  $('#dashboard').classList.toggle('browsingStats',showHistory);
  if (showHistory) {
    if (Date.now() - historyReadAt >= 10000 || historyDay !== controllerDay(s)) loadHistory();
  } else historyReadAt = 0;
  const forecastPage = link.hash === '#weather' && session.weather;
  $('#controllerPanel').hidden = !(link.hash === '#setup' && session.setup);
  $('#otaPanel').hidden = link.hash !== '#setup';
  if (!$('#otaPanel').hidden && snapshot.ready && receipt && session.ota && !firmware) {
    $('#otaPanel').open = true;
    loadFirmware();
    $('#otaPanel').scrollIntoView({block:'nearest'});
  }
  $('#accessPanel').hidden = link.hash !== '#setup' || !session.key;
  $('#logout').textContent = session.key ? 'Disconnect' : 'Sign in';
  if (!$('#controllerPanel').hidden) {
    $('#sensors').textContent = 'Field supply ' + on(s.field) + ' · ' +
      (!s.field ? 'Floats unavailable' : s.floatConflict ? 'Float conflict' :
       'Low float ' + (s.lowClosed ? 'wet' : 'dry') + ' · High float ' + (s.highClosed ? 'dry' : 'wet')) +
      ' · Valve ' + on(s.valve) + ' · Pump ' + on(s.pump);
    if (Date.now() - setupReadAt >= 4000) loadSetup();
    setupActions();
  } else setupDialog.close();
  $('#weatherPanel').hidden = !forecastPage;
  const locationPage = !$('#controllerPanel').hidden && session.weather;
  $('#zoneSettings').hidden = !locationPage;
  if (forecastPage || locationPage) {
    renderZone();
    if (!weatherData || Date.now() - weatherReadAt >= 10000) loadWeather();
    weatherActions();
  } else closeWeather();
  if (editing && !session.plan) loadPlan();
  if (!editing) closePlan();
  else { updatePlanActions(); refreshTarget(session, session.plan); }
  $('#clock').textContent = s.home.localMinute < 0 ? ' · No clock' : ' · ' + time(s.home.localMinute);
  let summary, rows;
  switch (link.hash) {
    case '#schedule':
      summary = s.weeklyEnabled ? 'Weekly watering is enabled.' : 'Weekly watering is off.';
      if (editing) {
        $('#savedPlan').textContent = s.nextDay ? 'Saved · ' + dayLabel.format(s.nextDay * 86400000) +
          ' at ' + time(s.nextMinute) + ' · ' + s.nextLitres + ' L · ' + planOutcome[s.nextOutcome] : summary;
        summary += ' Deferred water · ' + litres(s.weeklyEnabled ? s.nextDebtMl : (session.plan?.debtMl ?? 0));
      }
      rows = [
        ['Next day', s.nextDay ? new Date(s.nextDay * 86400000).toISOString().slice(0,10) : '—'],
        ['Start time', s.nextDay ? time(s.nextMinute) : '—'],
        ['Next dose', s.nextDay ? s.nextLitres + ' L' : '—'],
        ['Decision', s.nextOutcome], ['Rain credit applied', litres(s.nextRainMl)],
        ['Deferred water', litres(s.nextDebtMl)]
      ];
      break;
    case '#stats':
      summary = showHistory ? 'Water received, delivered and saved by local calendar period.' :
        'Current meter totals reported by the controller.';
      rows = [['Inlet', s.inletEnabled ? litres(s.inletMl) : 'Off'],
              ['Outlet', s.outletEnabled ? litres(s.outletMl) : 'Off'],
              ['Rain credit', litres(s.rainCreditMl)]];
      break;
    case '#weather':
      summary = 'Rain forecast and Open-Meteo settings for scheduled watering.';
      rows = [];
      break;
    case '#setup':
      summary = 'Current controller settings and connection details.';
      rows = [['Time zone', s.zone], ['Maximum per run', s.runLimit + ' L'],
              ['Local API', 'Version 1'], ['Inlet meter', on(s.inletEnabled)],
              ['Outlet meter', on(s.outletEnabled)], ['Dev.Mode', on(s.testing)]];
      break;
    default:
      summary = renderHome(s);
      rows = [];
  }
  $('#title').textContent = link.textContent;
  $('#summary').textContent = summary;
  $('#readings').replaceChildren(...rows.map(([name, value]) => {
    const item = document.createElement('div');
    const label = document.createElement('dt');
    const reading = document.createElement('dd');
    label.textContent = name;
    reading.textContent = value;
    if (name === 'Maximum per run') {
      const hint = document.createElement(session.schedule ? 'a' : 'span');
      hint.className = 'limitHint';
      if (session.schedule) hint.href = '#schedule';
      hint.textContent = 'Schedule → Weekly watering';
      reading.append(hint);
    }
    item.append(label, reading);
    return item;
  }));
}

function updateAge() {
  if (!lastRead || document.hidden) return;
  const seconds = Math.floor((Date.now() - lastRead) / 1000);
  $('#age').textContent = seconds < 2 ? 'Updated just now' : 'Updated ' + seconds + ' s ago';
  if (seconds >= 6 && $('#warning').hidden) {
    badge('Delayed', 'wait');
    $('#warning').hidden = false;
    $('#warning').textContent = 'Data may be out of date. Waiting for the controller.';
  }
}

class AccessError extends Error {}

const plan = $('#plan'), inputs = plan.elements, planDialog = $('#planDialog');
const days = ['Mon','Tue','Wed','Thu','Fri','Sat','Sun'].map(name => {
  const button = document.createElement('button');
  button.type = 'button';
  button.textContent = name.slice(0,2);
  button.setAttribute('aria-label', name);
  button.onclick = () => button.setAttribute('aria-pressed', button.getAttribute('aria-pressed') !== 'true');
  $('#weekdays').append(button);
  return button;
});
const scaled = ['collectArea10','waterArea10','retentionPermille','minimum10','cap10','et0Maximum10'];
let ticket, expiry;

function closePlan() {
  clearTimeout(expiry);
  ticket = null;
  planDialog.close();
}

function settingsReady() {
  return (session?.schedule || session?.weather || session?.setup) && !document.hidden && $('#warning').hidden && Date.now() - lastRead < 6000 &&
    snapshot?.ready && !snapshot.manualBusy && !snapshot.draining && !snapshot.home.waterPending &&
    !snapshot.testing && !snapshot.calibrating;
}

function updatePlanActions() {
  if ($('#scheduleEditor').hidden) return;
  const ready = settingsReady();
  if (!ready && ticket) {
    closePlan();
    messagePlan('Review again when the controller is connected and idle.', true);
  }
  $('#reviewPlan').disabled = !ready || $('#reloadPlan').disabled;
}

function messagePlan(text, error = false) {
  $('#planMessage').textContent = text;
  $('#planMessage').dataset.error = error;
}

function targetText(t, depth) {
  const source = t.source === 'automatic' ? '7-day ET₀ ' + (t.total100 / 100).toFixed(2) + ' mm' :
    t.source === 'fallback' ? 'Fallback (no complete week)' : 'Manual';
  return source + ' · ' + (depth ? (t.target / 10).toFixed(1) + ' mm' : t.target + ' L') +
    '/week' + (t.capped ? ' (capped)' : '');
}

async function refreshTarget(client, data) {
  if (!data?.settings || !data.settings.et0Mode || data.refreshing || Date.now() - data.readAt < 5000) return;
  data.refreshing = true;
  try {
    const latest = await settingsRequest(client);
    if (session !== client || client.plan !== data) return;
    $('#et0Saved').textContent = latest.revision === data.revision ?
      'Saved · ' + targetText(latest.et0, latest.settings.depth) : 'Settings changed. Reload saved settings.';
  } catch {
    if (session === client && client.plan === data) $('#et0Saved').textContent = 'Saved target unavailable';
  } finally {
    data.readAt = Date.now();
    data.refreshing = false;
  }
}

function targetUnit() {
  const depth = inputs.depth.value === '1';
  const available = depth && session.plan.et0.weather;
  inputs.et0Mode.options[1].disabled = !available;
  if (!available) inputs.et0Mode.value = '0';
  const automatic = inputs.et0Mode.value === '1';
  $('#targetLabel').textContent = automatic ? 'Fallback / week' : 'Weekly target';
  $('#et0Fields').hidden = inputs.et0Factor.disabled = inputs.et0Maximum10.disabled = !automatic;
  $('#et0Hint').textContent = !depth ? 'Litres use Manual. Select mm for Automatic ET₀.' :
    !available ? 'Enable Open-Meteo and save a location for Automatic ET₀.' :
    automatic ? 'Uses the last seven complete days. Without a full week, watering uses the fallback. Both targets must fit the run limit.' :
    'Automatic ET₀ adjusts the weekly target to recent grass water loss.';
  inputs.target.step = inputs.target.min = depth ? '0.1' : '1';
  inputs.target.max = depth ? '999.9' : '21000';
}
inputs.et0Mode.onchange = targetUnit;
inputs.depth.onchange = () => { targetUnit(); inputs.target.value = ''; inputs.target.focus(); };

function draftPlan(data) {
  const fields = {revision:data.revision};
  for (const key of Object.keys(data.settings)) {
    if (key === 'days') fields.days = days.reduce((v, b, i) =>
      b.getAttribute('aria-pressed') === 'true' ? v | (1 << i) : v, 0);
    else if (key === 'minute') {
      const [h,m] = inputs.start.value.split(':').map(Number);
      fields.minute = h * 60 + m;
    } else if (inputs[key].disabled) fields[key] = data.settings[key];
    else if (inputs[key].type === 'checkbox') fields[key] = Number(inputs[key].checked);
    else {
      const scale = scaled.includes(key) || (key === 'target' && inputs.depth.value === '1') ? 10 : 1;
      fields[key] = Math.round(Number(inputs[key].value) * scale);
    }
  }
  return fields;
}

async function settingsRequest(client, action = '', fields, resource = 'schedule') {
  const headers = {'X-PumpoMat-Key':client.key};
  if (action === '/review') headers['X-PumpoMat-Settings'] = JSON.stringify(fields);
  if (action && action !== '/review') headers['X-PumpoMat-Request'] = fields.id;
  const response = await fetch('/api/v1/' + resource + action, {
    method:action ? 'POST' : 'GET', headers, credentials:'omit', cache:'no-store',
    signal:AbortSignal.timeout(6000), redirect:'error'
  });
  const result = await response.json();
  if (!response.ok) throw new AccessError(result.error || ({
    403:'Sign in again.',
    409:'Settings changed, review expired or controller busy. Return to Home on the controller and reload saved settings.',
    500:'Save failed. Previous settings are still active.',
    503:'Controller unavailable. Check the simulator.'
  })[response.status] || 'Check the settings and try again.');
  return result;
}

const controllerForm = $('#controllerForm'), setupDialog = $('#setupDialog');
let setupReadAt, setupData, setupDirty, setupWriting, setupReading, setupReady;

function setupMessage(message, error = false) {
  $('#setupMessage').textContent = message;
  $('#setupMessage').dataset.error = error;
}

function clearSetup() {
  setupDialog.close();
  controllerForm.reset();
  controllerForm.querySelector('fieldset').disabled = true;
  setupData = null;
  setupReady = setupDirty = setupWriting = setupReading = false;
  setupReadAt = 0;
  $('#events').replaceChildren();
  for (const el of document.querySelectorAll('#controllerPanel details')) el.open = false;
  setupMessage('');
}

function setupActions() {
  const ready = setupReady && settingsReady() && !setupWriting;
  $('#reloadSetup').disabled = setupWriting || setupReading;
  $('#reviewSetup').disabled = !ready || !setupDirty;
  for (const b of document.querySelectorAll('#maintenance button,#events button')) b.disabled = !ready;
  if (!ready) setupDialog.close();
}

function showEvents(events) {
  const active = events.filter(e => e.active).length;
  $('#alertCount').textContent = active + ' active · ' + events.length + ' recorded';
  const list = $('#events');
  list.textContent = events.length ? '' : 'No alerts recorded.';
  for (const e of events) {
    const row = document.createElement('article'), label = document.createElement('div');
    const time = document.createElement('small');
    label.textContent = e.code + ' · ' + e.text;
    time.textContent = (e.active ? 'Active' : 'History') + ' · ' + e.when;
    label.append(time);
    row.append(label);
    if (e.action) {
      const button = document.createElement('button');
      button.textContent = e.action;
      button.onclick = () => confirmSetup(e.action + ' ' + e.code + '?',
        e.text + '\nThe event stays in history.', e.action, 'ack', e.id);
      row.append(button);
    }
    list.append(row);
  }
}

async function loadSetup(reload = false) {
  const client = session;
  if (!client?.setup || setupReading || setupWriting || setupDialog.open || document.hidden) return;
  setupReading = true;
  try {
    const data = await settingsRequest(client,'',null,'setup');
    const log = await settingsRequest(client,'',null,'alerts');
    if (client !== session || setupWriting) return;
    setupReady = data.panel === 'Ready';
    $('#panelState').textContent = snapshot?.testing ? 'TFT · Dev.Mode' : setupReady ? 'Ready' : 'TFT · ' + data.panel;
    if (!setupDirty || reload) {
      for (const [name,value] of Object.entries(data.settings)) {
        const input = controllerForm.elements.namedItem(name);
        if (input.type === 'checkbox') input.checked = value;
        else input.value = name === 'usableMl' ? value / 1000 : value;
      }
      setupData = data;
      setupDirty = false;
      if (reload) setupMessage('');
    } else if (setupData.revision !== data.revision) {
      setupMessage('Settings changed. Reload saved values before reviewing.',true);
      setupReady = false;
    }
    $('#limits').textContent = data.fillLimitMs ? 'Saved limits · Fill ' + Math.ceil(data.fillLimitMs/1000) +
      ' s · Drain ' + Math.ceil(data.drainLimitMs/1000) + ' s' : 'Tank span not calibrated.';
    showEvents(log.events);
    setupReadAt = Date.now();
  } catch {
    if (client === session) {
      setupReady = false;
      setupMessage('Controller details unavailable. Reload to try again.',true);
    }
  } finally {
    if (client === session) {
      setupReading = false;
      controllerForm.querySelector('fieldset').disabled = setupWriting || !setupData;
      setupActions();
    }
  }
}

function confirmSetup(title, detail, label, action, id) {
  if (!setupReady || !settingsReady() || $('#controllerPanel').hidden) return;
  $('#setupTitle').textContent = title;
  $('#setupReview').textContent = detail;
  $('#confirmSetup').textContent = label;
  $('#confirmSetup').onclick = () => {
    setupDialog.close();
    writeSetup(action,{id});
  };
  setupDialog.showModal();
  $('#backSetup').focus();
}

async function writeSetup(action, fields, changes) {
  const client = session;
  if (!client || setupWriting || !setupReady || !settingsReady()) return;
  setupWriting = true;
  controllerForm.querySelector('fieldset').disabled = true;
  setupActions();
  setupMessage('');
  try {
    const result = await settingsRequest(client,'/' + action,fields,action === 'ack' ? 'alerts' : 'setup');
    if (client !== session) return;
    if (action === 'review') {
      changes.push('Rain pump-out: ' + (result.pump ? result.pump + (fields.outlet ? ' L' : ' s') : 'Off'));
      if (fields.outlet !== setupData.settings.outlet && result.pump)
        changes.push('A full tank may start pump-out immediately.');
      if (result.timed) changes.push('Scheduled watering will use timing without outlet measurement.');
      if (fields.rainMinutes === 121) changes.push('Rain pump time limit disabled.');
      confirmSetup('Review changes',changes.join('\n'),'Save settings','save',result.id);
    } else {
      if (action === 'save') {
        setupDirty = false;
        weatherReadAt = 0;
        if (!client.plan?.dirty) client.plan = null;
      }
      setupMessage(action === 'save' ? 'Controller settings saved.' : action === 'ack' ?
        'Alert updated.' : 'Continue on the controller. Return to Home when finished.');
      setupReady = false;
    }
  } catch (e) {
    if (client === session) setupMessage(e instanceof AccessError ? e.message : 'Result unknown. Reload saved values.',true);
  } finally {
    if (client === session) {
      setupWriting = false;
      controllerForm.querySelector('fieldset').disabled = false;
      setupActions();
      if (!setupDialog.open) {
        setupReadAt = 0;
        loadSetup();
      }
    }
  }
}

$('#backSetup').onclick = () => setupDialog.close();
$('#reloadSetup').onclick = () => loadSetup(true);
controllerForm.oninput = () => { setupDirty = true; setupActions(); };
controllerForm.onsubmit = event => {
  event.preventDefault();
  if (!setupData || $('#reviewSetup').disabled) return;
  const fields = {revision:setupData.revision}, changes = [];
  for (const [name,old] of Object.entries(setupData.settings)) {
    const input = controllerForm.elements.namedItem(name), scale = name === 'usableMl' ? 1000 : 1;
    fields[name] = input.type === 'checkbox' ? input.checked : Math.round(input.valueAsNumber * scale);
    const display = v => typeof v === 'boolean' ? (v ? 'On' : 'Off') : v / scale;
    if (old !== fields[name]) changes.push(input.labels[0].textContent + ': ' + display(old) + ' → ' + display(fields[name]));
  }
  if (changes.length) writeSetup('review',fields,changes);
  else setupMessage('No changes to save.');
};
for (const button of document.querySelectorAll('#maintenance button')) {
  button.onclick = () => confirmSetup(button.textContent,
    'Open the prompt on the controller? Use its buttons to proceed or cancel. Unanswered prompts expire after 30 seconds.',
    'Open on TFT',button.dataset.task,setupData.revision);
}

// One bounded page at a time. Changing the metric or units reuses the
// same committed snapshot and never changes the TFT selection.
const statNames = {
  rain:'Estimated rain', pumpOut:'Rain pump-out', scheduled:'Scheduled',
  manual:'Manual', saved:'Saved', tap:'Tap fill'
};
const statColors = {
  rain:'#368bd0', pumpOut:'#008778', scheduled:'#df8a26',
  manual:'#9561c8', saved:'#56a64e', tap:'#368bd0'
};
const statMonths = ['','Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec'];
const statPeriods = [...document.querySelectorAll('#periods button')];
let historyPeriod = 'day', historyPage = 0, historyReadAt = 0, historyDay;
let historyData, historyRequest, historySelection = -1;

function controllerDay(s) {
  return s.utc > 0 ? Math.floor((s.utc + s.offsetMinutes * 60) / 86400) : 0;
}

function resetHistory() {
  historyPeriod = 'day';
  historyPage = historyReadAt = 0;
  historyRequest = historyData = null;
  historySelection = -1;
  $('#metric').value = 'lawn';
  $('#statUnit').value = 'ml';
  $('#history').hidden = $('#historyBody').hidden = true;
  for (const id of ['barPlot','historyDate','historyValue','historyCoverage','historyAmounts','historyNote','rangeNote','historyStatus'])
    $('#' + id).replaceChildren();
}

function statNumber(amount, unit, estimate = false) {
  const value = amount / 1000;
  const digits = unit === 'um' ? 2 : 3;
  const display = value > 0 && value < 0.01 && digits === 2 ? '<0.01' :
    value.toLocaleString('en', {maximumFractionDigits:digits});
  return (estimate ? '\u2248 ' : '') + display + (unit === 'um' ? ' mm' : ' L');
}

function statDate(b) {
  if (b.outside) return 'Outside history';
  if (historyPeriod === 'year') return b.year + ' year to date';
  if (historyPeriod === 'week') return 'Week ' + b.week + ' \u00b7 ' + b.year;
  return (b.day ? b.day + ' ' : '') + statMonths[b.month] + ' ' + b.year;
}

function svgPart(type, attrs) {
  const item = document.createElementNS('http://www.w3.org/2000/svg',type);
  for (const [key,value] of Object.entries(attrs)) item.setAttribute(key,value);
  return item;
}

function drawHistory() {
  const yearly = historyPeriod === 'year';
  const metric = $('#metric').value;
  const watering = metric === 'watering';
  const lawn = metric === 'lawn';
  const unit = yearly || watering ? $('#statUnit').value : lawn || metric === 'rain' ? 'um' : 'ml';
  const fields = lawn ? ['rain','pumpOut','scheduled','manual'] :
    watering ? ['scheduled','manual','saved'] : [metric];
  $('#metric').hidden = yearly;
  $('#statUnit').hidden = !yearly && !watering;
  $('#yearTitle').hidden = !yearly;
  $('#histogram').hidden = yearly;
  $('#historyBody').classList.toggle('annual',yearly);
  $('#historyBody').hidden = !historyData || historyData.state !== 'ready';
  $('#historyNote').textContent = '';
  if ($('#historyBody').hidden) return;
  const data = historyData, bars = data.bars;
  const selected = bars[historySelection];
  const targets = [
    ['Fixed target','manualTargetUm','referenceDays','#b95c00'],
    ['ET₀ demand','et0Um','et0Days','#007754']
  ];
  const height = bar => fields.reduce((sum,key) => sum + bar[key][unit],0);
  const peak = Math.max(1,...bars.map(height),...bars.map(b =>
    lawn ? Math.max(b.manualTargetUm || 0,b.et0Um || 0) : 0));
  const plot = $('#barPlot');
  const focusIndex = [...plot.children].indexOf(document.activeElement);
  plot.replaceChildren();
  if (!yearly) bars.forEach((b,i) => {
    const button = document.createElement('button');
    button.setAttribute('aria-pressed',i === historySelection);
    const total = height(b);
    const value = !b.activeDays ? b.gaps ? 'Gap' : '\u2014' : total && total < 100 ? '<0.1' :
      (total / 1000).toLocaleString('en',{notation:'compact',maximumFractionDigits:1});
    button.textContent = value;
    const svg = svgPart('svg',{'aria-hidden':true});
    let sum = 0;
    for (const key of fields) {
      const amount = b[key][unit];
      sum += amount;
      if (amount) svg.append(svgPart('rect',{x:0,width:'100%',y:100 - sum * 100 / peak + '%',
        height:amount * 100 / peak + '%',fill:statColors[key]}));
    }
    if (lawn) targets.forEach(([,key,count,color],index) => {
      if (!b[count]) return;
      const y = Math.max(2,Math.min(98,100 - b[key] * 100 / peak)) + '%';
      const coords = {x1:index ? '52%' : '0%',x2:index ? '100%' : '48%',y1:y,y2:y};
      svg.append(svgPart('line',{...coords,stroke:'white','stroke-width':5}),
        svgPart('line',{...coords,stroke:color,'stroke-width':3}));
    });
    const label = document.createElement('span');
    label.textContent = b.outside ? '\u2014' : b.week ? 'W' + b.week : b.day || statMonths[b.month];
    if (b.gaps && b.activeDays) label.textContent += '*';
    button.append(svg,label);
    button.title = statDate(b) + ' \u00b7 ' + (!b.activeDays ? b.gaps ? 'Gap' : 'No activity' :
      statNumber(total,unit,lawn || fields.some(k => b[k].estimated))) + (b.partial ? ' \u00b7 Partial' : '');
    button.setAttribute('aria-label',button.title);
    button.onclick = () => { historySelection = i; drawHistory(); };
    plot.append(button);
  });
  if (focusIndex >= 0) plot.children[focusIndex]?.focus({preventScroll:true});
  $('#historyPager').hidden = data.pages === 1 && historySelection === bars.length - 1;
  $('#older').disabled = historyPage + 1 >= data.pages;
  $('#latest').disabled = !historyPage && historySelection === bars.length - 1;
  $('#newer').disabled = !historyPage;
  const info = [unit === 'um' ? 'mm' : 'Litres',statDate(bars[0]) + ' \u2013 ' + statDate(bars.at(-1))];
  if (lawn && historyPeriod === 'week' && !historyPage) info.push('4-week average ' +
    (data.averageUm == null ? 'unavailable' : statNumber(data.averageUm,'um',true)));
  $('#rangeNote').textContent = info.join(' \u00b7 ');
  $('#historyDate').textContent = statDate(selected);
  const t = selected;
  const delivered = t.manual[unit] + t.scheduled[unit];
  const estimated = t.manual.estimated || t.scheduled.estimated;
  $('#historyValue').textContent = t.outside ? '\u2014' :
    !t.activeDays ? (t.gaps ? 'Incomplete coverage' : 'No recorded activity') :
    yearly || lawn ? statNumber(t.lawnUm,'um',true) :
    watering ? statNumber(delivered,unit,estimated) :
    statNumber(t[metric][unit],unit,metric === 'rain' || t[metric].estimated);
  const coverage = yearly ? ['Lawn water'] : [];
  if (t.activeDays) coverage.push(t.activeDays + (t.activeDays === 1 ? ' active day' : ' active days'));
  if ((lawn || yearly) && t.referenceDays) coverage.push('Schedule · ' + t.mode);
  if (t.gaps) coverage.push('Gaps in history');
  else if (t.partial) coverage.push('Period in progress');
  $('#historyCoverage').textContent = coverage.join(' \u00b7 ');
  const amounts = $('#historyAmounts');
  amounts.replaceChildren();
  function detail(label,value,color) {
    const row = document.createElement('div');
    row.className = 'historyAmount';
    const dot = svgPart('svg',{'aria-hidden':true,viewBox:'0 0 10 10'});
    dot.append(svgPart('circle',{cx:5,cy:5,r:5,fill:color}));
    const number = document.createElement('b');
    number.textContent = value;
    row.append(dot,label,number);
    amounts.append(row);
  }
  if (yearly || lawn) {
    for (const [label,key,count,color] of targets) {
      const days = t[count];
      detail(label,days ? statNumber(t[key],'um') + ' · ' + days + '/' + t.periodDays + ' days' : '—',color);
    }
  }
  if (t.activeDays || (!yearly && fields.length > 1)) {
    for (const key of yearly ? ['rain','pumpOut','scheduled','manual','saved','tap'] : fields) {
      const units = yearly ? key === 'rain' ? 'um' : ['tap','pumpOut'].includes(key) ? 'ml' : unit : unit;
      const quantity = statNumber(t[key][units],units,key === 'rain' || t[key].estimated);
      detail(statNames[key],t.activeDays ? quantity : '—',statColors[key]);
    }
    if (yearly || watering) detail('Saved share', t.savedPermille < 0 ? '\u2014' :
      (t.savedPermille / 10).toFixed(1) + '%',statColors.saved);
  }
  $('#historyNote').textContent = yearly ? 'Manual watering is excluded from the saved share.' :
    lawn ? 'Lawn water includes estimated rain, rain pump-out, scheduled and manual watering.' :
    watering ? 'Bars include water saved. The selected total shows delivered water only.' :
    metric === 'rain' ? 'Rainfall is estimated from rain pump-out and the collection area.' :
    'Volumes are recorded in litres.';
  if (yearly || lawn) $('#historyNote').textContent +=
    ' Fixed target uses the saved weekly rate divided across seven days. ET₀ includes completed days with observations, scaled by the lawn factor before any watering limit. Compare day counts.' +
    (yearly ? '' : ' Left marks show the fixed target and right marks show ET₀.');
  $('#historyNote').textContent += '  \u2248 Estimated \u00b7 \u2014 No activity \u00b7 * Gaps';
}

async function loadHistory(change = false) {
  const client = session;
  if (!client?.stats || document.hidden || $('#history').hidden) return;
  if (historyRequest && !change) return;
  const request = historyRequest = {};
  const day = controllerDay(snapshot);
  for (const button of statPeriods)
    button.setAttribute('aria-pressed',button.dataset.period === historyPeriod);
  if (change || !historyData) {
    historyData = null;
    historySelection = -1;
    $('#historyBody').hidden = true;
    $('#historyStatus').textContent = 'Reading history\u2026';
  }
  try {
    const data = await settingsRequest(client,'',null,'stats/' + historyPeriod + '/' + historyPage);
    if (client !== session || request !== historyRequest) return;
    if (data.page !== historyPage || !Array.isArray(data.bars) || data.bars.length > 8 ||
        (data.state === 'ready' && !data.bars.length)) throw new Error();
    historyData = data;
    if (historySelection < 0 || historySelection >= data.bars.length || historyDay !== day)
      historySelection = data.bars.length - 1;
    const state = {clock:'Waiting for the controller clock.',corrupt:'Damaged history. Totals unavailable.',
      unavailable:'History unavailable.'};
    $('#historyStatus').textContent = state[data.state] || (data.warning ? 'Storage warning. Showing committed history.' :
      data.pending ? 'Recent activity is waiting to be saved.' : '');
    drawHistory();
  } catch {
    if (client !== session || request !== historyRequest) return;
    historyData = null;
    $('#historyBody').hidden = true;
    $('#historyStatus').textContent = 'Could not read history. Try Refresh.';
  } finally {
    if (request === historyRequest) {
      historyRequest = null;
      historyDay = day;
      historyReadAt = Date.now();
    }
  }
}

function historyNavigate(period,page) {
  historyPeriod = period;
  historyPage = page;
  loadHistory(true);
}
for (const button of statPeriods) button.onclick = () => historyNavigate(button.dataset.period,0);
$('#metric').onchange = $('#statUnit').onchange = drawHistory;
$('#reloadHistory').onclick = () => loadHistory();
$('#older').onclick = () => historyNavigate(historyPeriod,historyPage + 1);
$('#newer').onclick = () => historyNavigate(historyPeriod,historyPage - 1);
$('#latest').onclick = () => historyNavigate(historyPeriod,0);

const weatherForm = $('#weatherForm'), wf = weatherForm.elements;
const weatherDialog = $('#weatherDialog');
let weatherData, weatherReadAt = 0, weatherBusy = false, weatherDirty = false;
let weatherTicket, weatherExpiry;

function closeWeather() {
  clearTimeout(weatherExpiry);
  weatherTicket = null;
  weatherDialog.close();
  $('#weatherReview').textContent = '';
}

// A Maps link is just a destination. Do not load a third-party map or send a location on input.
function mapLink(link, hint, lat, lon) {
  const valid = Number.isFinite(lat) && Math.abs(lat) <= 90 && Number.isFinite(lon) && Math.abs(lon) <= 180;
  if (valid) link.href = 'https://www.google.com/maps/search/?api=1&query=' + encodeURIComponent(lat + ',' + lon);
  else link.removeAttribute('href');
  link.hidden = !valid;
  hint.hidden = valid;
}

const zoneForm = $('#locationPanel'), zf = zoneForm.elements;
let zoneData, zoneDirty = false;
const regions = ['Africa','America','Antarctica','Arctic','Asia','Atlantic','Australia','Europe','Indian','Pacific'];
const browserZones = new Set(['Europe/Stockholm','Asia/Kathmandu','America/New_York',
  'Africa/Nairobi','Antarctica/McMurdo','Arctic/Longyearbyen','Atlantic/Reykjavik',
  'Australia/Sydney','Indian/Maldives','Pacific/Auckland',
  ...(Intl.supportedValuesOf?.('timeZone') || [])]);
const zoneNames = [...browserZones].sort();
for (const region of regions) {
  const group = document.createElement('optgroup');
  group.label = region;
  for (const name of zoneNames) {
    if (name.startsWith(region + '/')) group.append(new Option(name.replaceAll('_',' '), name));
  }
  if (group.children.length) zf.zoneChoice.append(group);
}
zf.zoneChoice.add(new Option('UTC', 'UTC'));

function selectCurrentZone(name) {
  const select = zf.zoneChoice;
  const previous = select.querySelector('[data-current]');
  if (previous && previous.value !== name) previous.remove();
  select.value = name;
  // A saved alias or a newer IANA city may be absent from this browser.
  if (select.selectedIndex < 0) {
    const current = new Option('Keep current · ' + name, name);
    current.dataset.current = 'true';
    select.prepend(current);
    select.value = name;
  }
}

function renderZone() {
  if (!snapshot) return;
  const {utc, offsetMinutes: offset, zone} = snapshot;
  $('#zoneName').textContent = zone;
  const stamp = new Date((utc + offset * 60) * 1000).toISOString();
  $('#zoneClock').textContent = utc > 0 ? stamp.slice(0,16).replace('T',' ') + ' · UTC' +
    (offset < 0 ? '−' : '+') + time(Math.abs(offset)) : 'Waiting for clock';
  const data = zoneData;
  $('#zoneStatus').textContent = !data ? '' : [
    data.zonePending ? (data.live ? 'Detection pending' : 'Detection needs Live / Open-Meteo in the simulator') : '',
    utc > 0 ? (data.rulesCovered ? 'Daylight saving ' + (data.daylight ? 'active' : 'inactive') :
        'Outside the 2024–2040 time zone rules') : ''
  ].filter(Boolean).join(' · ');
}

function showZoneChoice() {
  const manual = zf.zoneMode.value === 'manual';
  $('#manualZone').hidden = !manual;
  zf.zoneChoice.disabled = !manual;
  $('#zoneHint').textContent = !zoneData?.enabled ?
    'Enable Open-Meteo in Forecast to use Location.' : manual ?
    'This time zone controls watering and daily totals, even offline.' :
    'Use the time zone from the forecast location. Turning off Open-Meteo keeps the current zone in Manual mode.';
}

function zoneMessage(text, error = false) {
  $('#zoneMessage').textContent = text;
  $('#zoneMessage').dataset.error = error;
}

function checkLocation() {
  mapLink($('#locationMap'), $('#locationHint'), wf.latitude.valueAsNumber, wf.longitude.valueAsNumber);
}

$('#areaHelp').onclick = event => event.currentTarget.focus();

function clearWeather() {
  closeWeather();
  weatherForm.reset();
  zoneForm.reset();
  zoneForm.querySelector('fieldset').disabled = true;
  zoneData = null;
  zoneDirty = false;
  zoneMessage('');
  for (const id of ['zoneName','zoneClock','zoneHint','zoneStatus']) $('#' + id).textContent = '';
  checkLocation();
  mapLink($('#areaMap'), $('#setLocation'));
  $('#areaLinks').hidden = true;
  weatherData = null;
  weatherReadAt = 0;
  weatherBusy = weatherDirty = false;
  weatherForm.querySelector('fieldset').disabled = true;
  for (const id of ['provider','weatherTotal','weatherWindow','weatherChart','weatherSource','weatherMessage'])
    $('#' + id).replaceChildren();
}

function weatherMessage(text, error = false) {
  $('#weatherMessage').textContent = text;
  $('#weatherMessage').dataset.error = error;
}

function weatherActions() {
  if ($('#weatherPanel').hidden && $('#zoneSettings').hidden) return;
  const ready = settingsReady() && !weatherBusy && !!weatherData;
  $('#reloadZone').disabled = $('#reloadWeather').disabled = weatherBusy;
  $('#reviewZone').disabled = !zoneDirty || !zoneData || !settingsReady() || weatherBusy;
  $('#refreshWeather').disabled = !ready || !weatherData.canRefresh || weatherDirty;
  $('#reviewWeather').disabled = !ready;
  if (weatherTicket && !settingsReady()) closeWeather();
}

// The controller already applied the location offset at each endpoint.
// UTC accessors here prevent a second conversion to the browser's time zone.
function weatherClock(local) {
  const d = new Date(local * 1000);
  return time(d.getUTCHours() * 60 + d.getUTCMinutes());
}

function weatherChart(data) {
  const chart = $('#weatherChart');
  chart.replaceChildren();
  const source = data.live ? 'Live' : 'Simulation';
  const status = data.provider === 'Simulated' ? 'Simulated forecast' : source + ' · ' + data.provider;
  $('#provider').textContent = status + (data.state === 'ready' ? ' · Updated ' + data.ageMinutes + ' min ago' : '');
  $('#weatherSource').textContent = data.live ? 'Weather data by Open-Meteo \u00b7 CC BY 4.0' :
    'Select Live in the simulator\u2019s Forecast dialog to use Open-Meteo.';
  const mm = um => um > 0 && um < 50 ? '<0.1' : (um / 1000).toFixed(1);
  $('#weatherTotal').textContent = data.state === 'ready' ?
    mm(data.totalUm) + ' mm over ' + data.hours + ' h' : unavailable[data.state];
  $('#weatherWindow').textContent = '';
  if (data.state !== 'ready') return;
  $('#weatherWindow').textContent = mm(data.eligibleUm) + ' mm qualifies at ≥ ' + data.minimumPop + '% POP. ' +
    (data.locationTime ? 'Location time' : 'Controller time') +
    ' · 6 h intervals · Qualifying (green) / total rain.';
  const max = Math.max(1, ...data.blocks.map(b => b.totalUm));
  function row(...cells) {
    const el = document.createElement('div');
    el.className = 'rainRow';
    for (const cell of cells) {
      if (typeof cell !== 'string') el.append(cell);
      else {
        const label = document.createElement('span');
        label.textContent = cell;
        el.append(label);
      }
    }
    chart.append(el);
  }
  row('Interval','Rain','mm','POP');
  for (const b of data.blocks) {
    const label = document.createElement('span');
    const date = document.createElement('small');
    date.textContent = dayLabel.format(b.start * 1000);
    label.append(date, weatherClock(b.start) + '\u2013' + weatherClock(b.end));
    const ns = 'http://www.w3.org/2000/svg';
    const bars = document.createElementNS(ns,'svg');
    bars.setAttribute('aria-hidden','true');
    for (const [amount, fill] of [[b.totalUm,'#a0c8dd'],[b.eligibleUm,'#007968']]) {
      const rect = document.createElementNS(ns,'rect');
      rect.setAttribute('width', amount * 100 / max + '%');
      rect.setAttribute('height','100%');
      rect.setAttribute('fill',fill);
      bars.append(rect);
    }
    const values = document.createElement('span');
    const eligible = document.createElement('b');
    eligible.textContent = mm(b.eligibleUm);
    values.append(eligible, ' / ' + mm(b.totalUm));
    values.setAttribute('aria-label', mm(b.eligibleUm) + ' qualifying of ' + mm(b.totalUm) + ' mm');
    row(label, bars, values, b.peakPop + '%');
  }
}

async function loadWeather(reload = false) {
  const client = session;
  if (!client?.weather || weatherBusy || document.hidden || weatherDialog.open) return;
  weatherBusy = true;
  weatherActions();
  try {
    const data = await settingsRequest(client, '', null, 'weather');
    if (client !== session) return;
    // Scheduling always uses the saved location, even with an unsaved forecast draft.
    mapLink($('#areaMap'), $('#setLocation'), data.latitudeE6 == null ? null : data.latitudeE6 / 1e6,
      data.longitudeE6 == null ? null : data.longitudeE6 / 1e6);
    $('#areaLinks').hidden = false;
    if (!zoneDirty || reload === 'zone') {
      const location = data.zoneChoice === 'location';
      const name = location ? snapshot.zone : data.zoneChoice;
      selectCurrentZone(name);
      zf.zoneMode.options[1].disabled = !data.enabled;
      zf.zoneMode.value = location ? 'location' : 'manual';
      zoneData = data;
      zoneDirty = false;
      zoneForm.querySelector('fieldset').disabled = false;
      if (reload === 'zone' || $('#zoneMessage').dataset.error === 'true') zoneMessage('');
      showZoneChoice();
    } else if (data.revision !== zoneData.revision) {
      zoneMessage('Settings changed. Reload the saved time zone.', true);
      zf.zoneMode.options[1].disabled = !data.enabled;
    }
    renderZone();
    if (!weatherDirty || reload === true) {
      wf.enabled.checked = data.enabled;
      wf.latitude.value = data.latitudeE6 === null ? '' : data.latitudeE6 / 1e6;
      wf.longitude.value = data.longitudeE6 === null ? '' : data.longitudeE6 / 1e6;
      checkLocation();
      wf.hours.value = data.hours;
      wf.minimumPop.value = data.minimumPop;
      weatherData = data;
      weatherDirty = false;
      weatherForm.querySelector('fieldset').disabled = false;
      if (reload === true || $('#weatherMessage').dataset.error === 'true') weatherMessage('');
    } else if (data.revision !== weatherData.revision) {
      weatherMessage('Saved settings changed. Reload saved settings before editing.',true);
    }
    weatherChart(data);
  } catch (e) {
    if (client === session) {
      $('#weatherChart').replaceChildren();
      if (weatherData) weatherData.canRefresh = false;
      $('#weatherTotal').textContent = 'Forecast unavailable';
      $('#provider').textContent = $('#weatherWindow').textContent = '';
      zoneMessage('Could not read the time zone. Reload saved settings.',true);
      weatherMessage('Could not load weather. Reload saved settings.',true);
    }
  } finally {
    if (client === session) {
      weatherReadAt = Date.now();
      weatherBusy = false;
      weatherActions();
    }
  }
}

zoneForm.oninput = () => { zoneDirty = true; showZoneChoice(); zoneMessage(''); weatherActions(); };
$('#reloadZone').onclick = () => loadWeather('zone');
zoneForm.onsubmit = event => {
  event.preventDefault();
  if (!zoneData || !zoneDirty) return;
  const zoneChoice = zf.zoneMode.value === 'location' ? 'location' : zf.zoneChoice.value;
  weatherAction('review', {revision:zoneData.revision, zoneChoice}, true);
};
weatherForm.oninput = () => { checkLocation(); weatherDirty = true; weatherMessage(''); weatherActions(); };
$('#reloadWeather').onclick = () => loadWeather(true);
$('#backWeather').onclick = closeWeather;
weatherDialog.oncancel = closeWeather;

async function weatherAction(action, fields, zone = false) {
  const message = zone ? zoneMessage : weatherMessage;
  const client = session;
  if (!client || weatherBusy || !settingsReady() || !(zone ? zoneData : weatherData)) return;
  weatherBusy = true;
  zoneForm.querySelector('fieldset').disabled = true;
  weatherForm.querySelector('fieldset').disabled = true;
  weatherActions();
  try {
    const result = await settingsRequest(client, '/' + action, fields, 'weather');
    if (client !== session) return;
    if (action === 'review') {
      if (!settingsReady() || (zone ? $('#zoneSettings').hidden : $('#weatherPanel').hidden)) return;
      $('#weatherTitle').textContent = $(zone ? '#reviewZone' : '#reviewWeather').textContent;
      weatherTicket = {...result, zone};
      $('#weatherReview').textContent = zone ?
        (fields.zoneChoice === 'location' ? 'Location · Use the time zone from Open-Meteo.' : 'Manual · ' + fields.zoneChoice) +
        '\nThis changes the clock for watering and daily totals.' :
        (fields.enabled ? 'On' : 'Off') + ' · ' + fields.hours +
        ' hours \u00b7 Minimum POP ' + fields.minimumPop + '%\n' +
        (fields.latitudeE6 === null ? 'No location' : fields.latitudeE6 / 1e6 + ', ' + fields.longitudeE6 / 1e6) +
        '\n\n' + (fields.enabled && result.live ? 'Live forecasts send this location to Open-Meteo.' :
          fields.enabled ? 'Using simulated weather.' : 'Watering will ignore forecast rain.') +
        (result.manualTarget ? '\nWeekly watering switches to Manual using the fallback target.' : '') +
        (result.manualFallback ? '\nTime zone switches to Manual and keeps ' + snapshot.zone + '.' : '') +
        '\nChanging settings clears the cached forecast.';
      weatherDialog.showModal();
      weatherExpiry = setTimeout(() => { closeWeather(); message('Review expired. Review again.',true); },30000);
    } else {
      message(action === 'save' ? (zone ? 'Time zone saved.' : 'Weather settings saved.') : 'Refresh requested.');
      if (zone) zoneDirty = false;
      else weatherDirty = false;
      weatherReadAt = 0;
      if (action === 'save') {
        $('#weatherChart').replaceChildren();
        $('#weatherTotal').textContent = 'Updating forecast…';
        $('#weatherWindow').textContent = '';
        if (client.plan?.settings && !client.plan.dirty) client.plan = null;
      }
    }
  } catch (e) {
    if (client !== session) return;
    message(e instanceof AccessError ? e.message : 'Result unknown. Reload saved settings.',true);
    if (!(e instanceof AccessError)) weatherData = null;
  } finally {
    if (client === session) {
      weatherBusy = false;
      zoneForm.querySelector('fieldset').disabled = !zoneData;
      weatherForm.querySelector('fieldset').disabled = !weatherData;
      weatherActions();
    }
  }
}

weatherForm.onsubmit = event => {
  event.preventDefault();
  if (!weatherData) return;
  const coordinate = input => input.value === '' ? null : Math.round(input.valueAsNumber * 1e6);
  const latitudeE6 = coordinate(wf.latitude), longitudeE6 = coordinate(wf.longitude);
  if ((latitudeE6 === null) !== (longitudeE6 === null) || (wf.enabled.checked && latitudeE6 === null))
    return weatherMessage('Enter both coordinates to enable the forecast.',true);
  weatherAction('review',{revision:weatherData.revision,enabled:wf.enabled.checked,
    latitudeE6, longitudeE6, hours:wf.hours.valueAsNumber, minimumPop:wf.minimumPop.valueAsNumber});
};
$('#refreshWeather').onclick = () => weatherAction('refresh',{id:weatherData.revision});
$('#saveWeather').onclick = () => {
  const reviewed = weatherTicket;
  closeWeather();
  if (reviewed) weatherAction('save',reviewed,reviewed.zone);
};

async function loadPlan(saved = false) {
  closePlan();
  const client = session;
  if (client.weather && (!weatherData || Date.now() - weatherReadAt >= 10000)) loadWeather();
  client.plan = {};
  plan.hidden = true;
  $('#reloadPlan').disabled = true;
  messagePlan('Reading settings\u2026');
  try {
    const data = await settingsRequest(client);
    if (client !== session) return;
    const s = data.settings;
    inputs.enabled.checked = !!s.enabled;
    inputs.rain.checked = !!s.rain;
    client.plan = data;
    data.readAt = Date.now();
    $('#et0Saved').textContent = 'Saved · ' + targetText(data.et0, s.depth);
    inputs.et0Mode.value = s.et0Mode;
    inputs.et0Factor.value = s.et0Factor;
    inputs.depth.value = s.depth;
    targetUnit();
    inputs.target.value = s.target / (s.depth ? 10 : 1);
    inputs.start.value = time(s.minute);
    days.forEach((b,i) => b.setAttribute('aria-pressed', !!(s.days & (1 << i))));
    for (const key of scaled) inputs[key].value = s[key] / 10;
    for (const key of ['runLimit','memoryDays','pumpOut']) inputs[key].value = s[key];
    $('#pumpUnit').textContent = 'Automatic pump-out (' + (data.metered ? 'litres' : 'seconds') + ')';
    plan.hidden = false;
    messagePlan(saved ? 'Settings saved.' : '');
  } catch (e) {
    if (client === session) messagePlan((saved ? 'Saved. ' : '') + 'Could not read settings. Reload saved settings.', true);
  } finally {
    if (client === session) { $('#reloadPlan').disabled = false; updatePlanActions(); }
  }
}
$('#reloadPlan').onclick = () => loadPlan();
$('#backPlan').onclick = closePlan;
planDialog.oncancel = closePlan;
function markPlanDirty() {
  if (session?.plan) session.plan.dirty = true;
}
plan.oninput = markPlanDirty;
$('#weekdays').addEventListener('click', markPlanDirty);
plan.onsubmit = async event => {
  event.preventDefault();
  const client = session;
  if ($('#reviewPlan').disabled || !client?.plan?.settings || !settingsReady()) return;
  const fields = draftPlan(client.plan);
  const review = ticket = {client};
  $('#reviewPlan').disabled = $('#reloadPlan').disabled = true;
  messagePlan('');
  try {
    const p = await settingsRequest(client, '/review', fields);
    if (ticket !== review || !settingsReady()) return updatePlanActions();
    if (JSON.stringify(fields) !== JSON.stringify(draftPlan(client.plan))) {
      closePlan();
      messagePlan('Draft changed. Review again.', true);
      return;
    }
    review.id = p.id;
    $('#planDose').textContent = p.day ? p.litres + ' L \u00b7 ' + dayLabel.format(p.day * 86400000) +
      ' at ' + time(p.minute) : fields.enabled ? 'Waiting for clock' : 'Schedule off';
    const volume = ml => (ml / 1000).toLocaleString('en', {maximumFractionDigits:2}) + ' L';
    $('#planDetails').textContent = targetText(p.et0, fields.depth) + '\n' + (p.day ? 'Next run \u00b7 ' + planOutcome[p.outcome] + '\nBase dose ' + p.nominal +
      ' L \u00b7 Rain credit ' + volume(p.rainMl) + '\nForecast ' + volume(p.forecastMl) +
      ' \u00b7 Carry forward ' + volume(p.carryMl) + '\n' : '') +
      'Automatic pump-out \u00b7 ' + (fields.pumpOut ? fields.pumpOut + (client.plan.metered ? ' L' : ' seconds') : 'Off');
    $('#planWarnings').textContent = [
      p.clearDebt && 'This clears existing watering debt.',
      p.timed && 'No outlet meter. Timed watering estimates the delivered volume.',
      p.enablePump && 'A full tank can start pumping immediately.'
    ].filter(Boolean).join('\n');
    $('#savePlan').textContent = p.timed ? 'Accept timed & save' : 'Save settings';
    planDialog.showModal();
    expiry = setTimeout(() => { closePlan(); messagePlan('Review expired. Review again.',true); }, 30000);
  } catch (e) {
    if (ticket === review) {
      closePlan();
      messagePlan(e instanceof AccessError ? e.message : 'Review failed. No changes sent.', true);
    }
  } finally {
    if (session === client) { $('#reloadPlan').disabled = false; updatePlanActions(); }
  }
};
$('#savePlan').onclick = async () => {
  if (!ticket?.id || !settingsReady()) return updatePlanActions();
  const review = ticket;
  closePlan();
  plan.hidden = $('#reloadPlan').disabled = true;
  messagePlan('Saving\u2026');
  try {
    await settingsRequest(review.client, '/save', review);
    weatherReadAt = 0;
    if (session === review.client) await loadPlan(true);
  } catch (e) {
    if (session !== review.client) return;
    $('#reloadPlan').disabled = false;
    plan.hidden = !(e instanceof AccessError);
    messagePlan(e instanceof AccessError ? e.message : 'Save result unknown. Reload saved settings before editing.', true);
  }
};


// Only the expected version survives a controller reboot. No ticket, file or
// command is restored. A fresh authenticated status read decides the result.
const receiptKey = 'sprinkl.ota.result';
let receipt, firmware;
try { receipt = JSON.parse(sessionStorage.getItem(receiptKey)); } catch { /* optional */ }
const otaResults = {original:'No updates yet', installed:'Installed', interrupted:'Interrupted',
  cancelled:'Cancelled', 'write-failed':'Storage error', invalid:'Verification failed',
  'rolled-back':'Rolled back', recovery:'USB recovery needed'};
const otaWait = ms => new Promise(resolve => setTimeout(resolve,ms));

function resetFirmware() {
  firmware = null;
  $('#otaPanel').open = false;
  $('#otaFile').value = '';
  $('#otaBody').hidden = true;
  $('#otaUnavailable').textContent = '';
}

function otaView(state, message, error = false) {
  if (state !== firmware) return;
  $('#otaMessage').textContent = message;
  $('#otaMessage').dataset.error = error;
  $('#otaPick').hidden = !!state.file;
  $('#otaCandidate').hidden = !state.candidate;
  $('#otaInstall').hidden = !state.review;
  $('#otaCancel').hidden = !state.id || state.final;
  $('#otaTransfer').hidden = !state.upload;
  $('#otaCheck').hidden = !state.check;
}

async function otaRequest(state,action,body,extra = {},bound = true) {
  if (state !== firmware) throw new Error();
  const headers = {'X-PumpoMat-Key':state.client.key,...extra};
  if (state.id && bound) headers['X-PumpoMat-Request'] = state.id;
  if (body) headers['Content-Type'] = 'application/octet-stream';
  const response = await fetch('/api/v1/ota/'+action,{
    method:action === 'status' ? 'GET' : 'POST', headers, body, credentials:'omit',
    redirect:'error', cache:'no-store', signal:AbortSignal.timeout(8000)
  });
  if (!response.ok) throw Object.assign(new Error(),{code:response.status});
  return response.json();
}

function showFirmwareStatus(status) {
  $('#otaHost').textContent = location.host;
  $('#otaMode').textContent = status.simulated ? 'Simulator' : 'Controller';
  $('#otaCurrent').textContent = status.version+' · #'+status.sequence;
  $('#otaLast').textContent = otaResults[status.result] || 'Unknown';
  $('#otaApproval').textContent = status.localApproval ? 'On' : 'Off';
  $('#otaHelp').textContent = status.simulated ?
    'Use next.pmu or third.pmu from the ota-sil folder beside PumpoMat.exe. Only virtual storage changes.' :
    'Choose a signed PumpoMat package from this device.';
}

function otaFinish(state,message,error = false) {
  if (state !== firmware) return;
  firmware = {client:session,check:true};
  $('#otaFile').value = '';
  $('#otaFile').disabled = false;
  otaView(firmware,message,error);
}

async function loadFirmware() {
  if (!session || !$('#otaPanel').open || firmware?.file || firmware?.loading) return;
  const state = firmware = {client:session,loading:true};
  $('#otaBody').hidden = true;
  $('#otaUnavailable').textContent = !session.ota ?
    'Updates require a supported controller, password protection and an operator sign-in. Check Setup → Connectivity → Web access on the controller.' : 'Checking controller…';
  if (!session.ota) { state.loading = false; return; }
  try {
    const status = await otaRequest(state,'status');
    if (state !== firmware) return;
    $('#otaUnavailable').textContent = '';
    $('#otaBody').hidden = false;
    showFirmwareStatus(status);
    const idle = status.phase === 'idle';
    $('#otaFile').disabled = !idle;
    $('#otaFile').value = '';
    state.check = !idle;
    let message = idle ? '' : 'An update is already in progress. Check status again shortly.';
    if (idle && receipt) {
      const installed = status.result === 'installed' && status.sequence === receipt.sequence &&
        status.version === receipt.version;
      message = installed ? 'Update confirmed. Running '+status.version+'.' :
        status.result === 'rolled-back' ? 'Update rolled back. Still running '+status.version+'.' :
        'Update not confirmed. Check the running version before trying again.';
      receipt = null;
      try { sessionStorage.removeItem(receiptKey); } catch { /* optional */ }
      otaView(state,message,!installed);
    } else otaView(state,message);
  } catch {
    if (state !== firmware) return;
    $('#otaUnavailable').textContent = 'Status unavailable. Resume the simulator or check Wi-Fi, then reopen this section.';
  } finally { state.loading = false; }
}

$('#otaPanel').ontoggle = loadFirmware;
$('#otaCheck').onclick = loadFirmware;
$('#otaFile').onchange = async event => {
  const state = firmware, file = event.target.files[0];
  if (!file || !state || state.file) return;
  if (!/\.pmu$/i.test(file.name) || file.size <= 224 || file.size > 224+0x1a0000+96*1024)
    return otaFinish(state,'Choose a complete .pmu package. A .bin file cannot be installed here.',true);
  state.file = file;
  state.check = false;
  otaView(state,'Checking the signed package header…');
  try {
    const candidate = await otaRequest(state,'review',file.slice(0,224),{'X-PumpoMat-Size':String(file.size)});
    if (state !== firmware) return;
    if (!candidate.id || file.size !== 224+candidate.firmwareBytes+candidate.webBytes) throw new Error();
    state.id = candidate.id;
    state.candidate = candidate;
    state.review = true;
    $('#otaVersion').textContent = candidate.version+' · #'+candidate.sequence;
    $('#otaSize').textContent = file.name+' · '+Math.ceil(candidate.firmwareBytes/1024)+' KiB firmware + '+
      Math.ceil(candidate.webBytes/1024)+' KiB web app';
    $('#otaImpact').textContent = 'Installation pauses watering and restarts the controller. '+
      (candidate.localApproval ? 'You will need to press Approve on the controller.' : 'No local approval is required.');
    otaView(state,'Review expires in 60 seconds.');
    $('#otaInstall').scrollIntoView({block:'nearest'});
    setTimeout(() => {
      if (firmware === state && state.review) otaFinish(state,'Review expired. Choose the file again.',true);
    },60000);
  } catch (e) {
    otaFinish(state,e.code === 422 ? 'Package rejected. Check the signature, version, device and available space.' :
      e.code === 409 ? 'Controller busy. Close other reviews and return the controller to Home.' :
      'Review unavailable. No install request was sent.',true);
  }
};

$('#otaCancel').onclick = async () => {
  const state = firmware;
  if (!state?.id || state.final || state.cancelled) return;
  state.cancelled = true;
  state.review = false;
  otaView(state,'Cancelling…');
  try {
    await otaRequest(state,'cancel');
    otaFinish(state,'Update cancelled.');
  } catch { otaFinish(state,'Cancellation not confirmed. Check status before trying again.',true); }
};

function otaProgress(state,stage,offset) {
  const percent = Math.floor(100*offset/(state.file.size-224));
  $('#otaStage').textContent = stage;
  $('#otaPercent').textContent = percent+'%';
  $('#otaProgress').value = percent;
}

async function otaReconnect(state) {
  otaProgress(state,'Verifying update',state.file.size-224);
  otaView(state,'Keep power on. The controller will restart after verification.');
  for (let attempt=0; attempt<32 && state===firmware; ++attempt) {
    await otaWait(500);
    try {
      const status = await otaRequest(state,'status',undefined,{},false);
      if (state !== firmware) return;
      if (status.phase === 'idle') {
        state.client.rebooting = false;
        state.file = null;
        await loadFirmware();
        poll(state.client);
        return;
      }
    } catch (e) {
      if (state !== firmware) return;
      if (e.code === 403) {
        forget(state.client.key);
        reset('Sign in to check the firmware result.');
        if (location.hash !== '#setup') location.hash = 'setup';
        if (receipt?.saved) location.reload();
        return;
      }
    }
    if (attempt===1 || attempt===7) {
      otaProgress(state,attempt===1 ? 'Restarting' : 'Checking controller',state.file.size-224);
      otaView(state,'Waiting for the controller to restart. Keep power on.');
    }
  }
  if (state !== firmware) return;
  state.client.rebooting = false;
  otaFinish(state,'Result unknown. Keep power on. If the address changed, open the address shown under Web access on the controller.',true);
  poll(state.client);
}

$('#otaInstall').onclick = async () => {
  const state = firmware;
  if (!state?.review) return;
  state.review = false;
  otaView(state,'Requesting installation…');
  try {
    await otaRequest(state,'install');
    let status;
    do {
      await otaWait(350);
      if (state!==firmware || state.cancelled) return;
      status = await otaRequest(state,'status');
      if (state.cancelled || state!==firmware) return;
      if (status.phase === 'approval') otaView(state,'Press Approve on the controller within 60 seconds, or cancel here.');
      else if (!['receiving','requested'].includes(status.phase)) throw new Error();
    } while (status.phase !== 'receiving');
    state.upload = true;
    otaProgress(state,'Uploading',0);
    otaView(state,'Keep this page open and keep power on.');
    const length = state.file.size-224;
    for (let pos=0; pos<length;) {
      const end = Math.min(pos+4096,length);
      if (end===length) {
        state.final = true;
        state.client.rebooting = true;
        clearTimeout(timer);
        state.client.request?.abort();
        receipt = {version:state.candidate.version,sequence:state.candidate.sequence};
        try { sessionStorage.setItem(receiptKey,JSON.stringify(receipt)); receipt.saved = true; } catch { /* optional */ }
        otaView(state,'Sending the final chunk. Keep power on.');
      }
      let ack;
      try {
        ack = await otaRequest(state,'chunk',state.file.slice(224+pos,224+end),{'X-PumpoMat-Offset':String(pos)});
      } catch {
        if (state!==firmware || state.cancelled) return;
        if (state.final) return otaReconnect(state);
        // A lost response is never permission to repeat a write.
        ack = await otaRequest(state,'status');
      }
      if (state!==firmware || state.cancelled) return;
      if (ack.offset !== end) {
        if (state.final) return otaReconnect(state);
        throw new Error();
      }
      pos = end;
      otaProgress(state,'Uploading',pos);
    }
    return otaReconnect(state);
  } catch (e) {
    if (state!==firmware || state.cancelled) return;
    otaFinish(state,e.code===409 ? 'Update declined, expired or stopped. Check the controller.' :
      'Transfer interrupted. Check status before starting a new review. Nothing will be resent automatically.',true);
  }
};

async function read(client, path) {
  const controller = new AbortController();
  client.request = controller;
  const timeout = setTimeout(() => controller.abort(), 6000);
  try {
    const response = await fetch('/api/v1/' + path, {
      headers: {'X-PumpoMat-Key': client.key},
      signal: controller.signal,
      cache: 'no-store', redirect: 'error', credentials: 'omit'
    });
    if (response.status === 403) {
      forget(client.key);
      throw new AccessError(client.key ? 'Session rejected or expired. Sign in again.' : '');
    }
    if (response.status === 404) throw new AccessError('This controller does not support API version 1.');
    if (!response.ok) throw new Error();
    return await response.json();
  } finally {
    clearTimeout(timeout);
    client.request = null;
  }
}

async function poll(client) {
  if (document.hidden || client !== session || client.request || client.rebooting) return;
  clearTimeout(timer);
  const sequence = client.sequence;
  try {
    if (!client.checked) {
      const info = await read(client, 'info');
      if (session !== client || document.hidden) return;
      if (info.apiVersion !== 1 || !Array.isArray(info.features) || !['status','home'].every(f => info.features.includes(f)))
        throw new AccessError('Incompatible controller. Update the controller to support Home.');
      client.ota = !!client.key && info.role === 'operator' && info.features.includes('ota');
      client.setup = info.features.includes('setup') && info.features.includes('alerts');
      client.stats = info.features.includes('stats');
      client.weather = info.features.includes('weather');
      client.schedule = info.features.includes('schedule');
      client.watering = info.features.includes('watering');
      client.checked = true;
    }
    const data = await read(client, 'status');
    if (session !== client || document.hidden) return;
    if (sequence !== client.sequence) return poll(client);
    if (![0,1].includes(data?.ready) ||
        !['manualStatus','activeAlerts','nextOutcome','zone'].every(k => typeof data[k] === 'string') ||
        !['utc','offsetMinutes','tankPercent','pump','valve','draining','manualBusy','weeklyEnabled',
          'manualAllowed','drainMsPerL','jobTimed','weeklyJob','inletEnabled','outletEnabled','inletWarning','outletTrip','requestedLitres','deliveredMl',
          'lowClosed','highClosed','field','floatConflict','calibrating','testing','runLimit','nextDay','nextMinute','nextLitres',
          'inletMl','outletMl','rainCreditMl','nextRainMl','nextDebtMl'].every(k => Number.isFinite(data[k])))
      throw new Error();
    if (data.nextDay < 0 || data.nextDay > 100000000) throw new Error();
    const h = data.home;
    if (!h || !['usableMl','inletRate10','outletRate10','credit10','localMinute','nextDepth100',
        'forecastHours','forecastUm'].every(k => Number.isInteger(h[k])) ||
        h.localMinute < -1 || h.localMinute >= 1440 || data.tankPercent < -1 || data.tankPercent > 100 ||
        (h.forecastState === 'ready' ? h.forecastUm < 0 : !Object.hasOwn(unavailable, h.forecastState)))
      throw new Error();
    if (client.watering && (!['manualDefault','manualMax','waterPending'].every(k => Number.isInteger(h[k])) ||
        h.manualMax < 0 || h.manualMax > data.runLimit)) throw new Error();
    reconcile(client, data);
    snapshot = data;
    lastRead = Date.now();
    client.delay = data.testing || data.manualBusy || data.home.waterPending || client.reconcile ? 750 : 2000;
    $('#login').hidden = true;
    nav.hidden = $('#dashboard').hidden = false;
    $('#warning').hidden = true;
    badge(data.ready ? 'Connected' : 'Starting', data.ready ? 'ok' : 'wait');
    updateAge();
    render();
  } catch (error) {
    if (session !== client || document.hidden || client.rebooting) return;
    if (error instanceof AccessError) return reset(error.message);
    if (!snapshot) return reset('Controller unavailable. Check the controller and Wi-Fi, then try again.');
    client.checked = false;
    client.delay = Math.min(client.delay * 2, 30000);
    badge('Reconnecting', 'wait');
    $('#warning').hidden = false;
    $('#warning').textContent = 'Connection lost. Showing the last readings while we reconnect.';
    showWater();
    updatePlanActions();
  }
  timer = setTimeout(() => poll(client), client.delay);
}

function connectWithKey(value) {
  session = {key: value, checked: false, sequence: 0};
  key.value = '';
  $('#error').textContent = '';
  key.disabled = connect.disabled = true;
  badge('Connecting', 'wait');
  poll(session);
}

async function accessRequest(action, token, proof, replacement, remember = false) {
  const headers = {};
  if (token) headers['X-PumpoMat-Key'] = token;
  if (proof) headers['X-PumpoMat-Proof'] = proof;
  if (replacement) headers['X-PumpoMat-New'] = replacement;
  if (remember) headers['X-PumpoMat-Remember'] = '1';
  const response = await fetch('/api/v1/access/' + action, {
    method:'POST', headers, credentials:'omit', redirect:'error', cache:'no-store',
    signal:AbortSignal.timeout(6000), keepalive:action === 'logout'
  });
  if (!response.ok) throw new AccessError(response.status === 429 ? 'Too many attempts. Wait 30 seconds.' :
    response.status === 422 ? 'Choose a different password, 16\u201332 characters without spaces.' :
    response.status === 403 ? action === 'pair' ? 'Pairing code expired or already used.' : 'Password rejected.' :
    'Access request failed. Check the controller.');
  return response.headers.get('X-PumpoMat-Session');
}

async function signIn(proof, pairing = false) {
  if (session || connect.disabled) return;
  const remember = !pairing && $('#remember').checked;
  key.value = '';
  key.disabled = connect.disabled = true;
  badge('Connecting','wait');
  try {
    const token = await accessRequest(pairing ? 'pair' : 'login', '', proof, '', remember);
    if (!token) throw new Error();
    if (remember) {
      try { localStorage.setItem(remembered, token); } catch { /* This tab only. */ }
    }
    connectWithKey(token);
  } catch (e) {
    reset(e instanceof AccessError ? e.message : 'Unable to sign in. Check the controller.');
  }
}

$('form').onsubmit = event => {
  event.preventDefault();
  if (!/^[!-~]{1,32}$/.test(key.value)) return reset('Enter your web password.');
  signIn(key.value);
};
$('#passwordForm').onsubmit = async event => {
  event.preventDefault();
  const client = session, message = $('#passwordMessage');
  const old = $('#currentPassword').value, next = $('#newPassword').value;
  if (!client?.key || $('#changePassword').disabled) return;
  if (!/^[!-~]{16,32}$/.test(next) || next !== $('#repeatPassword').value || old === next) {
    message.textContent = 'Use a different password and make sure the new passwords match.';
    return;
  }
  $('#changePassword').disabled = true;
  try {
    await accessRequest('change', client.key, old, next);
    if (client === session) {
      forget(client.key);
      reset('Password changed. Sign in with the new password.');
    }
  } catch (e) {
    if (client === session) message.textContent = e instanceof AccessError ? e.message : 'Check your connection and sign in again.';
  } finally {
    $('#changePassword').disabled = false;
  }
};
$('#show').onclick = () => {
  const visible = key.type === 'password';
  key.type = visible ? 'text' : 'password';
  $('#show').setAttribute('aria-pressed', String(visible));
  $('#slash').toggleAttribute('hidden', !visible);
};
$('#logout').onclick = () => {
  if (session?.key) {
    forget(session.key);
    accessRequest('logout',session.key).catch(() => {});
  }
  reset();
  key.focus();
};
window.addEventListener('hashchange', render);
// Hand off only a verified key during navigation. Consume it once, even if
// this is a fresh visit. Never store drafts, pending actions or review IDs.
const reloadSlot = 'sprinkl.reload.v2';
window.addEventListener('pagehide', event => {
  try {
    if (!event.persisted && session?.key && snapshot) {
      sessionStorage.setItem(reloadSlot, JSON.stringify({key: session.key, at: Date.now()}));
    } else sessionStorage.removeItem(reloadSlot);
  } catch { /* Storage disabled. Manual login still works. */ }
  reset();
});

function resumeReload() {
  let saved;
  try {
    const raw = sessionStorage.getItem(reloadSlot);
    sessionStorage.removeItem(reloadSlot);
    if (!raw || performance.getEntriesByType('navigation')[0]?.type !== 'reload') return;
    saved = JSON.parse(raw);
  } catch { return; }
  const age = Date.now() - saved?.at;
  if (!(age >= 0 && age < 30000) || typeof saved?.key !== 'string' ||
      !saved.key || saved.key.length > key.maxLength) return;
  $('#login').hidden = true;
  connectWithKey(saved.key);
}
document.addEventListener('visibilitychange', () => {
  if (!session) return;
  clearTimeout(timer);
  if (document.hidden) { closeWeather(); closePlan(); cancelReview(); session.request?.abort(); }
  else { updateAge(); poll(session); }
});
setInterval(() => { updateAge(); weatherActions(); updatePlanActions(); if (!document.hidden) showWater(); }, 1000);
reset();
if (pairCode) {
  if (/^[A-Z2-9]{32}$/.test(pairCode)) signIn(pairCode,true);
  else reset('Invalid pairing code.');
} else {
  resumeReload();
  if (!session) {
    let token = '';
    try { token = localStorage.getItem(remembered) || ''; } catch { /* Manual login. */ }
    $('#login').hidden = true;
    connectWithKey(token);
  }
}
