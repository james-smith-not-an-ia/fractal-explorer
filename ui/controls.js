// The controls. Each shows its value at once and reports it through `change`; what is sent to C++ is paced by the caller.
const clamp = (value, low, high) => Math.min(high, Math.max(low, value));

export function element(tag, attributes = {}, ...children) {
  const made = document.createElement(tag);
  for (const [name, value] of Object.entries(attributes)) {
    if (name.startsWith('on')) made.addEventListener(name.slice(2), value);
    else if (value === true) made.setAttribute(name, '');
    else if (value !== false && value !== undefined) made.setAttribute(name, value);
  }
  made.append(...children);
  return made;
}

export function format(spec, value) {
  if (spec.step >= 1) return String(Math.round(value));
  const size = Math.max(Math.abs(spec.min), Math.abs(spec.max));
  return value.toFixed(size >= 20 ? 0 : size <= 4 ? 3 : 2);
}

/// Follows a pointer from its press on `target` until it is released, wherever it goes.
function follow(target, begin, move, end) {
  target.addEventListener('pointerdown', event => {
    if (event.button !== 0) return;
    event.preventDefault();
    target.setPointerCapture(event.pointerId);
    target.classList.add('held');
    target.focus?.({ preventScroll: true });
    begin(event);
  });
  target.addEventListener('pointermove', event => { if (target.classList.contains('held')) move(event); });
  for (const type of ['pointerup', 'pointercancel', 'lostpointercapture'])
    target.addEventListener(type, () => { if (target.classList.contains('held')) { target.classList.remove('held'); end?.(); } });
}

/// A slider that is caught anywhere on its row. Shift makes it ten times finer; a double click gives the first value back.
export function slider(spec, label, change) {
  const { min, max, log } = spec;
  const toPlace = value => log ? Math.log(value / min) / Math.log(max / min) : (value - min) / (max - min);
  const toValue = place => {
    const value = log ? min * (max / min) ** place : min + (max - min) * place;
    return clamp(spec.step ? Math.round(value / spec.step) * spec.step : value, min, max);
  };
  const output = element('output');
  const row = element('div', { class: 'slider', role: 'slider', tabindex: 0, 'aria-label': label, 'aria-valuemin': min, 'aria-valuemax': max },
    element('i'), element('b'), element('span', {}, label), output);
  let value = spec.initial, place = 0, x = 0;
  const show = () => {
    row.style.setProperty('--at', clamp(toPlace(value), 0, 1).toFixed(4));
    row.dataset.far = toPlace(value) > 0.76;
    output.textContent = format(spec, value);
    row.setAttribute('aria-valuenow', value);
    row.dataset.changed = Math.abs(value - spec.initial) > 1e-9;
  };
  const give = next => {
    if (next === value) return;
    value = next;
    show();
    change(value);
  };
  follow(row, event => {
    const box = row.getBoundingClientRect();
    x = event.clientX;
    place = event.shiftKey ? toPlace(value) : clamp((event.clientX - box.x - 7) / (box.width - 14), 0, 1);
    give(toValue(place));
  }, event => {
    const width = row.getBoundingClientRect().width - 14;
    place = clamp(place + (event.clientX - x) / width * (event.shiftKey ? 0.1 : 1), 0, 1);
    x = event.clientX;
    give(toValue(place));
  });
  row.addEventListener('dblclick', () => give(spec.initial));
  row.addEventListener('keydown', event => {
    const way = { ArrowLeft: -1, ArrowDown: -1, ArrowRight: 1, ArrowUp: 1 }[event.key];
    if (!way) return;
    event.preventDefault();
    event.stopPropagation();
    give(spec.step ? clamp(value + way * spec.step * (event.shiftKey ? 10 : 1), min, max) : toValue(clamp(toPlace(value) + way * (event.shiftKey ? 0.002 : 0.02), 0, 1)));
  });
  show();
  return { row, get held() { return row.classList.contains('held'); }, set(next) { if (!this.held && next !== value) { value = next; show(); } } };
}

export function toggle(spec, label, change) {
  const row = element('button', { class: 'switch', role: 'switch', 'aria-checked': spec.initial > 0, onclick: () => {
    const on = row.getAttribute('aria-checked') !== 'true';
    row.setAttribute('aria-checked', on);
    change(on ? 1 : 0);
  } }, element('span', {}, label), element('i'));
  return { row, set(value) { row.setAttribute('aria-checked', value > 0); } };
}

/// The map of the quadratic Julia sets: the Mandelbrot set, whose every point c is one of them.
export function constantPad(change, initial) {
  const canvas = element('canvas', { width: 280, height: 190 });
  const spot = element('div', { class: 'spot' });
  const output = element('output');
  const pad = element('div', { class: 'pad', tabindex: 0, 'aria-label': 'c' }, canvas, spot, output);
  const centre = -0.55, half = 1.25, aspect = canvas.width / canvas.height;
  paintMap(canvas, centre, half);
  let c = initial;
  const show = () => {
    spot.style.left = `${((c[0] - centre) / (half * aspect) + 1) * 50}%`;
    spot.style.top = `${(1 - c[1] / half) * 50}%`;
    output.textContent = `c = ${c[0].toFixed(4)} ${c[1] < 0 ? '−' : '+'} ${Math.abs(c[1]).toFixed(4)} i`;
  };
  let x = 0, y = 0;
  const at = event => {
    const box = pad.getBoundingClientRect();
    return [centre + ((event.clientX - box.x) / box.width * 2 - 1) * half * aspect, (1 - (event.clientY - box.y) / box.height * 2) * half];
  };
  const give = next => {
    c = [clamp(next[0], -2, 2), clamp(next[1], -2, 2)];
    show();
    change(c);
  };
  follow(pad, event => { x = event.clientX; y = event.clientY; if (!event.shiftKey) give(at(event)); }, event => {
    if (event.shiftKey) {
      const box = pad.getBoundingClientRect();
      give([c[0] + (event.clientX - x) / box.width * half * aspect * 0.1, c[1] - (event.clientY - y) / box.height * half * 0.1]);
    } else {
      give(at(event));
    }
    x = event.clientX;
    y = event.clientY;
  });
  show();
  return { row: pad, set(next) { if (!pad.classList.contains('held')) { c = next; show(); } } };
}

function paintMap(canvas, centre, half) {
  const context = canvas.getContext('2d'), { width, height } = canvas;
  const image = context.createImageData(width, height);
  for (let j = 0; j < height; ++j)
    for (let i = 0; i < width; ++i) {
      const cx = centre + ((i + 0.5) / width * 2 - 1) * half * width / height, cy = (1 - (j + 0.5) / height * 2) * half;
      let x = 0, y = 0, n = 0;
      for (; n < 90 && x * x + y * y < 64; ++n) [x, y] = [x * x - y * y + cx, 2 * x * y + cy];
      const at = (j * width + i) * 4;
      const t = n === 90 ? 0 : Math.sqrt((n + 1 - Math.log2(Math.log2(x * x + y * y) / 2)) / 90);
      image.data.set(n === 90 ? [6, 8, 18, 235] : [40 + 190 * t, 60 + 170 * t, 120 + 135 * t, 60 + 180 * t], at);
    }
  context.putImageData(image, 0, 0);
}
