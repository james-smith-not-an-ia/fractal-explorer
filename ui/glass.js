// Tells the engine where the glass is. Every element of the class `glass` is a panel: its rectangle, its corner, how much it
// is tinted (data-glass) and how visible it is go to C++, which draws the glass itself and gives the page the inputs that start
// there. While something moves they are measured at each frame; at rest, never.
export function trackGlass(send) {
  let quiet = 0, scheduled = false, last = '';
  const measure = () => {
    const list = [];
    for (const element of document.querySelectorAll('.glass')) {
      if (element.hidden) continue;
      const style = getComputedStyle(element);
      const opacity = Number(style.opacity);
      if (opacity < 0.01) continue;
      const box = element.getBoundingClientRect();
      list.push(box.x, box.y, box.width, box.height, parseFloat(style.borderTopLeftRadius) || 0, 1, Number(element.dataset.glass) || 0.5, opacity);
    }
    return list;
  };
  const step = () => {
    scheduled = false;
    const list = measure(), text = list.map(value => value.toFixed(2)).join();
    if (text !== last) {
      last = text;
      quiet = 0;
      send(new Float32Array(list));
    } else {
      ++quiet;
    }
    if (quiet < 12) schedule();
  };
  const schedule = () => {
    if (scheduled) return;
    scheduled = true;
    requestAnimationFrame(step);
  };
  const stir = () => { quiet = 0; schedule(); };
  addEventListener('resize', stir);
  for (const type of ['transitionrun', 'transitionend', 'toggle']) document.addEventListener(type, stir, true);
  const sizes = new ResizeObserver(stir);
  for (const element of document.querySelectorAll('.glass')) sizes.observe(element);
  new MutationObserver(stir).observe(document.body, { attributes: true, attributeFilter: ['class', 'hidden'], subtree: true });
  stir();
}
