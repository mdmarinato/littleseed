// Render the on-screen keypad using the same state as the physical keyboard.
import { KEY_LAYOUT, KEY_LABELS } from '../board/cardputer-adv.js';

export function bindMomentary(el, down, up) {
  let releaseFrame = 0;
  let pointerId = null;
  const press = () => {
    cancelAnimationFrame(releaseFrame);
    down();
  };
  const release = () => {
    cancelAnimationFrame(releaseFrame);
    releaseFrame = requestAnimationFrame(up);
  };
  el.addEventListener('pointerdown', e => {
    if (e.button !== 0 || pointerId !== null) return;
    e.preventDefault();
    pointerId = e.pointerId;
    el.setPointerCapture(pointerId);
    press();
  });
  const releasePointer = e => {
    if (pointerId !== e.pointerId) return;
    pointerId = null;
    release();
  };
  el.addEventListener('pointerup', releasePointer);
  el.addEventListener('pointercancel', releasePointer);
  el.addEventListener('lostpointercapture', releasePointer);
  el.addEventListener('click', e => {
    if (e.detail !== 0) return;
    press();
    release();
  });
}

export function renderKeypad(root, kb) {
  root.innerHTML = '';
  const els = new Map();
  for (const row of KEY_LAYOUT) {
    const r = document.createElement('div');
    r.className = 'row';
    for (const k of row) {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'key';
      b.dataset.key = k;
      b.setAttribute('aria-label', k === 'space' ? 'Space' : KEY_LABELS[k] ?? k.toUpperCase());
      bindMomentary(b, () => kb.press(k), () => kb.release(k));
      els.set(k, b);
      r.append(b);
    }
    root.append(r);
  }
  return {
    sync() { for (const [k, b] of els) b.classList.toggle('on', kb.isPressed(k)); },
  };
}
