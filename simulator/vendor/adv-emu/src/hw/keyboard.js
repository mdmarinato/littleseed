// Track the state of the 56 keys by name. See KEY_LAYOUT.
// Use e.code so a physical key maps to the same simulated key on AZERTY and QWERTY.
const CODE_MAP = {
  Backspace: 'del', Enter: 'enter', NumpadEnter: 'enter', Space: 'space', Tab: 'tab',
  ShiftLeft: 'shift', ShiftRight: 'shift', ControlLeft: 'ctrl', ControlRight: 'ctrl',
  AltLeft: 'alt', AltRight: 'alt', MetaLeft: 'opt', MetaRight: 'opt', Escape: 'fn',
  Backquote: '`', Minus: '-', Equal: '=', BracketLeft: '[', BracketRight: ']',
  Backslash: '\\', Semicolon: ';', Quote: "'", Comma: ',', Period: '.', Slash: '/',
};

export function codeToKey(code) {
  if (CODE_MAP[code]) return CODE_MAP[code];
  const m = /^Key([A-Z])$/.exec(code) || /^Digit(\d)$/.exec(code);
  return m ? m[1].toLowerCase() : null;
}

export class Keyboard {
  constructor() { this.down = new Map(); this.prev = new Set(); }

  press(name, input = name) {
    if (!this.down.has(name)) this.down.set(name, new Set());
    this.down.get(name).add(input);
  }

  release(name, input = name) {
    const inputs = this.down.get(name);
    if (inputs?.delete(input) && inputs.size === 0) this.down.delete(name);
  }

  // Call once per frame after the firmware loop.
  update() { this.prev = new Set(this.down.keys()); }

  isPressed(name) { return this.down.has(name); }
  wasPressed(name) { return this.down.has(name) && !this.prev.has(name); }
  wasReleased(name) { return !this.down.has(name) && this.prev.has(name); }
  pressedKeys() { return [...this.down.keys()]; }
  isShift() { return this.down.has('shift'); }

  bindDom(target = window) {
    const inField = e => e.target?.closest?.('textarea,input,select');
    target.addEventListener('keydown', e => {
      if (inField(e)) return;
      const k = codeToKey(e.code);
      if (!k || (e.code === 'Tab' && e.target?.id !== 'screen')) return;
      if (e.target?.closest?.('button') && (k === 'enter' || k === 'space')) return;
      if (e.code !== 'Tab') e.preventDefault();
      this.press(k, e.code);
    });
    target.addEventListener('keyup', e => {
      const k = codeToKey(e.code);
      if (k) this.release(k, e.code);
    });
    target.addEventListener('blur', () => this.down.clear());
  }
}
