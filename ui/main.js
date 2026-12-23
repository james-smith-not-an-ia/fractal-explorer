import { trackGlass } from './glass.js';
import { constantPad, element, slider, toggle } from './controls.js';
import { change as changeLanguage, current as language, t } from './i18n.js';

const $ = id => document.getElementById(id);
const call = (name, ...values) => webFront.cppFunction(`fx.${name}`)(...values);
const quietly = promise => promise.catch(error => console.warn(error));

// ---------------------------------------------------------------- commands, paced

// While a value travels to C++, only the newest one waits behind it: a slider never leaves a queue.
const waiting = new Map(), travelling = new Set();
function send(key, name, ...values) {
  if (travelling.has(key)) { waiting.set(key, [name, values]); return; }
  travelling.add(key);
  quietly(call(name, ...values)).finally(() => {
    travelling.delete(key);
    const next = waiting.get(key);
    if (next) { waiting.delete(key); send(key, next[0], ...next[1]); }
  });
}

// ---------------------------------------------------------------- the page

let catalog, state, kind, controls = new Map(), pad;

const icons = {
  home: '<path d="M4 11.5 12 4l8 7.5M6.5 10v9.5h11V10"/>',
  camera: '<path d="M4 8h3.5L9 5.5h6L16.500 8H20v11H4Z"/><circle cx="12" cy="13" r="3.4"/>',
  eye: '<path d="M2.500 12S6 5.500 12 5.500 21.500 12 21.500 12 18 18.500 12 18.500 2.500 12 2.500 12Z"/><circle cx="12" cy="12" r="2.800"/>',
  full: '<path d="M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5"/>',
  help: '<circle cx="12" cy="12" r="8.500"/><path d="M9.700 9.600a2.400 2.400 0 1 1 3.400 2.500c-.8.400-1.100.9-1.100 1.700M12 16.600v.1"/>',
};

function buildTools() {
  const button = (icon, label, action) => {
    const made = element('button', { title: t(label), 'aria-label': t(label), onclick: action });
    made.innerHTML = icons[icon] ? `<svg viewBox="0 0 24 24">${icons[icon]}</svg>` : '';
    return made;
  };
  const other = button('', 'Change language', () => { changeLanguage(); build(); });
  other.className = 'language';
  other.textContent = language() === 'fr' ? 'EN' : 'FR';
  $('tools').replaceChildren(button('home', 'Whole view', home), button('camera', 'Save a picture', save), button('eye', 'Hide the interface', hide),
    button('full', 'Full screen', () => quietly(call('fullscreen'))), button('help', 'Help', help), other);
}

function buildGallery() {
  const tiles = [];
  catalog.kinds.forEach((entry, index) => {
    if (entry.solid && !catalog.kinds[index - 1].solid) tiles.push(element('div', { class: 'gap' }));
    tiles.push(element('button', { role: 'tab', 'data-id': entry.id, title: `${t(entry.name)}   ${entry.formula}`, style: `background-image:url(thumbs/${entry.id}.jpg)`, onclick: () => select(entry.id) },
      element('span', {}, t(entry.name))));
  });
  $('gallery').replaceChildren(...tiles);
}

function buildPalettes() {
  $('palettes').replaceChildren(...catalog.palettes.map(palette => element('button', {
    role: 'radio', 'data-id': palette.id, 'data-name': t(palette.name), 'aria-label': t(palette.name),
    style: `background-image:linear-gradient(90deg, ${[...palette.colours, palette.colours[0]].join()});background-size:100%`,
    onclick: () => { state.palette = palette.id; showState(); quietly(call('palette', palette.id)); } })));
}

function buildInspector() {
  $('name').textContent = t(kind.name);
  $('summary').textContent = t(kind.summary);
  $('formula').textContent = t(kind.formula);
  $('places').replaceChildren(...kind.presets.map(place => element('button', { onclick: () => go(place.id) }, t(place.name))));
  controls = new Map();
  pad = undefined;
  const groups = Map.groupBy(kind.params, spec => spec.group);
  $('groups').replaceChildren(...[...groups].map(([group, specs]) => {
    const rows = [];
    if (group === 'Constant' && kind.id === 'julia') {
      pad = constantPad(([x, y]) => {
        controls.get('cx').set(x);
        controls.get('cy').set(y);
        send('cx', 'set', 'cx', x);
        send('cy', 'set', 'cy', y);
      }, [state.values.cx, state.values.cy]);
      rows.push(pad.row);
    }
    for (const spec of specs) {
      const control = (spec.toggle ? toggle : slider)(spec, t(spec.label), value => {
        state.values[spec.key] = value;
        if (pad && (spec.key === 'cx' || spec.key === 'cy')) pad.set([state.values.cx, state.values.cy]);
        send(spec.key, 'set', spec.key, value);
      });
      controls.set(spec.key, control);
      rows.push(control.row);
    }
    // What a fractal is made of comes first and open; the camera can wait.
    return element('details', { open: group !== 'Camera' }, element('summary', {}, t(group)), ...rows);
  }));
}

function showState() {
  for (const tile of $('gallery').querySelectorAll('button')) tile.setAttribute('aria-selected', tile.dataset.id === state.kind);
  for (const swatch of $('palettes').children) swatch.setAttribute('aria-checked', swatch.dataset.id === state.palette);
  for (const [key, control] of controls) control.set(state.values[key]);
  pad?.set([state.values.cx, state.values.cy]);
}

function build() {
  document.documentElement.lang = language();
  kind = catalog.kinds.find(entry => entry.id === state.kind);
  buildTools();
  buildGallery();
  buildPalettes();
  buildInspector();
  buildPosition();
  buildHelp();
  showState();
}

async function refresh() {
  state = JSON.parse(await call('state'));
  const next = catalog.kinds.find(entry => entry.id === state.kind);
  if (next !== kind) {
    kind = next;
    buildInspector();
    buildPosition();
    document.querySelector('#inspector .scroll').scrollTop = 0;
  }
  showState();
}

async function select(id) {
  await quietly(call('select', id));
  await refresh();
  $('gallery').querySelector(`[data-id="${id}"]`)?.scrollIntoView({ inline: 'nearest', block: 'nearest', behavior: 'smooth' });
}
async function go(place) { await quietly(call('preset', place)); await refresh(); }
const home = () => go('home');

let toastTimer;
function toast(text, time = 3200) {
  const box = $('toast');
  box.textContent = text;
  box.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { box.hidden = true; }, time);
}

async function save() {
  // The fractal alone, without the interface: that is what one wants to keep.
  try { toast(`${t('Saved:')} ${await call('save')}`, 5000); } catch (error) { toast(`${t('The picture was not saved:')} ${error.message}`, 6000); }
}
function hide() {
  if (document.body.classList.toggle('bare')) toast(t('Press H to bring the interface back'), 2200);
}
function help() { $('help').hidden = !$('help').hidden; }

function buildHelp() {
  const lines = [['Drag', 'move the plane, turn a solid'], ['Right drag', 'move a solid\'s camera'], ['Wheel', 'zoom about the pointer (Ctrl: finer)'], ['Arrows', 'move, or turn'], [['+', '−'], 'zoom'],
    [['Page ↑', 'Page ↓'], 'next or previous fractal'], [['R'], 'whole view'], [['S'], 'save a picture'], [['H'], 'hide the interface'], [['Shift'], 'on a slider: ten times finer'],
    ['Double click', 'on a slider: its first value']];
  const keys = key => typeof key === 'string' ? [t(key)] : key.flatMap((name, i) => [i ? ' ' : '', element('kbd', {}, name)]);
  $('help').replaceChildren(element('h2', {}, t('Exploring')), element('dl', {}, ...lines.flatMap(([key, text]) => [element('dt', {}, ...keys(key)), element('dd', {}, t(text))])));
}

// ---------------------------------------------------------------- where one is

let status = {};
const fields = {};

function buildPosition() {
  const rows = kind.solid ? [] : [['x', 'Re'], ['y', 'Im']];
  for (const key of Object.keys(fields)) delete fields[key];
  $('position').replaceChildren(...rows.map(([key, label]) => {
    fields[key] = element('input', { spellcheck: 'false', 'aria-label': label, onfocus: event => event.target.select(), onkeydown: event => {
      event.stopPropagation();
      if (event.key === 'Escape') event.target.blur();
      if (event.key !== 'Enter') return;
      const numbers = [fields.x.value, fields.y.value].map(text => text.trim().replace(',', '.').replace('−', '-'));
      event.target.blur();
      quietly(call('go', ...numbers, status.magnification)).then(known => { if (!known) toast(t('This is not a place: write two numbers.')); });
    } });
    return element('label', {}, element('span', {}, label), fields[key]);
  }));
}

const digits = '⁰¹²³⁴⁵⁶⁷⁸⁹';
function showZoom(value) {
  const box = $('zoom');
  if (value < 1e5) {
    box.textContent = `×${value < 10 ? value.toFixed(2) : Math.round(value).toLocaleString(language())}`;
  } else {
    const power = Math.floor(Math.log10(value));
    box.textContent = `×${(value / 10 ** power).toFixed(1)}·10${[...String(power)].map(digit => digits[digit]).join('')}`;
  }
}

/// How deep one is, over the tiers of precision that lead there.
function drawGauge() {
  const canvas = $('gauge'), context = canvas.getContext('2d'), { width, height } = canvas;
  context.clearRect(0, 0, width, height);
  if (kind.solid) return;
  const deep = (kind.id === 'mandelbrot' || kind.id === 'julia') && state.values.power === 2;
  const end = deep ? 27.2 : status.doubles ? 12.9 : 4.9;
  const place = power => 3 + Math.min(1, Math.max(0, (power + 0.8) / (end + 0.8))) * (width - 6);
  context.fillStyle = 'rgba(255,255,255,0.16)';
  context.beginPath();
  context.roundRect(0, height / 2 - 4, width, 8, 4);
  context.fill();
  const now = place(Math.log10(status.magnification));
  const colour = context.createLinearGradient(0, 0, width, 0);
  colour.addColorStop(0, '#7cc7ff');
  colour.addColorStop(1, '#c792ff');
  context.fillStyle = colour;
  context.beginPath();
  context.roundRect(0, height / 2 - 4, Math.max(8, now), 8, 4);
  context.fill();
  context.fillStyle = 'rgba(255,255,255,0.55)';
  context.fillRect(place(3.2), height / 2 - 9, 2, 18);  // where floats end
  context.fillStyle = '#fff';
  context.beginPath();
  context.arc(now, height / 2, 9, 0, 7);
  context.fill();
}

/// The time of the last frames.
const pulse = [];
function drawPulse(ms) {
  pulse.push(ms);
  if (pulse.length > 40) pulse.shift();
  const canvas = $('pulse'), context = canvas.getContext('2d'), { width, height } = canvas;
  context.clearRect(0, 0, width, height);
  const top = Math.max(20, ...pulse), step = width / 40;
  pulse.forEach((value, i) => {
    const tall = Math.max(3, value / top * (height - 4));
    context.fillStyle = `rgba(150, 205, 255, ${0.25 + 0.7 * i / pulse.length})`;
    context.fillRect(i * step, height - tall, step - 2, tall);
  });
}

let drawn = '';
async function watch() {
  try {
    const text = await call('status');
    if (text !== drawn) {
      drawn = text;
      const before = status;
      status = JSON.parse(text);
      if (status.magnification !== before.magnification) showZoom(status.magnification);
      const tier = $('tier'), deep = status.precision === 'perturbation';
      tier.textContent = kind.solid ? '3D' : t(status.precision);
      tier.classList.toggle('deep', deep || kind.solid);
      if (fields.x && document.activeElement?.tagName !== 'INPUT') {
        if (fields.x.value !== status.x) fields.x.value = status.x;
        if (fields.y.value !== status.y) fields.y.value = status.y;
      }
      drawGauge();
      const complete = status.samples >= status.of;
      if (!complete || before.samples !== status.samples) drawPulse(status.ms);
      const work = complete ? t('complete') : status.progress > 0 ? `${t('refining')} ${status.samples}/${status.of}` : `${t('moving')} · ${Math.round(status.scale * 100)} %`;
      $('rate').textContent = `${complete ? '–' : status.fps.toFixed(0)} fps · ${status.ms.toFixed(1)} ms\n${work}`;
      $('rate').style.whiteSpace = 'pre';
      $('progress').style.transform = `scaleX(${status.progress})`;
      $('device').textContent = status.device;
      if (status.error && status.error !== before.error) toast(status.error, 8000);
    }
  } catch (error) {
    console.warn(error);
  }
  setTimeout(watch, 100);
}

// ---------------------------------------------------------------- the keyboard

addEventListener('keydown', event => {
  if (event.key === 'F11') {
    event.preventDefault();
    if (!event.repeat) quietly(call('fullscreen'));
    return;
  }
  if (event.target.tagName === 'INPUT' || event.ctrlKey || event.altKey || event.metaKey) return;
  const step = event.shiftKey ? 0.02 : 0.1;
  const next = by => select(catalog.kinds[(catalog.kinds.indexOf(kind) + by + catalog.kinds.length) % catalog.kinds.length].id);
  const actions = {
    ArrowLeft: () => call('nudge', -step, 0, 0), ArrowRight: () => call('nudge', step, 0, 0), ArrowUp: () => call('nudge', 0, step, 0), ArrowDown: () => call('nudge', 0, -step, 0),
    '+': () => call('nudge', 0, 0, 1), '=': () => call('nudge', 0, 0, 1), '-': () => call('nudge', 0, 0, -1),
    PageDown: () => next(1), PageUp: () => next(-1), r: home, s: save, h: hide, f: () => call('fullscreen'), '?': help,
    Escape: () => { if (!$('help').hidden) help(); else if (document.body.classList.contains('bare')) hide(); },
  };
  const action = actions[event.key.length === 1 ? event.key.toLowerCase() : event.key];
  if (!action) return;
  event.preventDefault();
  const done = action();
  if (done?.catch) quietly(done);
});
addEventListener('contextmenu', event => event.preventDefault());
$('gallery').addEventListener('wheel', event => { if (event.deltaY) $('gallery').scrollBy({ left: event.deltaY * 2 }); }, { passive: true });

document.body.classList.add('waiting');
await webFront.ready;
[catalog, state] = (await Promise.all([call('catalog'), call('state')])).map(text => JSON.parse(text));
build();
trackGlass(list => send('panels', 'panels', list));
watch();
if (location.hash === '#bare') document.body.classList.add('bare');  // started with --no-ui
requestAnimationFrame(() => requestAnimationFrame(() => {
  document.body.classList.remove('waiting');
  quietly(call('ready'));
}));
