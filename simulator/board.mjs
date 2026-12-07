import { Display } from 'adv-emu/src/hw/display.js';
import { Keyboard } from 'adv-emu/src/hw/keyboard.js';
import { Buttons } from 'adv-emu/src/hw/buttons.js';
import { BOARD } from 'adv-emu/src/board/cardputer-adv.js';
import { bindMomentary, renderKeypad } from 'adv-emu/src/ui/keypad.js';

export function mountBoard() {
  const { width, height } = BOARD.display;
  new Display(document.getElementById('screen'), width, height);

  const keyboard = new Keyboard();
  keyboard.bindDom();
  const buttons = new Buttons();
  buttons.bindDom();
  const keypad = renderKeypad(document.getElementById('keypad'), keyboard);

  const controls = [
    [document.getElementById('btn-g0'), 'G0'],
    [document.getElementById('btn-side'), 'SIDE'],
  ];
  for (const [control, button] of controls) {
    bindMomentary(control, () => buttons.set(button, true), () => buttons.set(button, false));
  }

  return {
    keyboard,
    buttons,
    update() {
      keypad.sync();
      for (const [control, button] of controls) {
        control.classList.toggle('on', buttons.isPressed(button));
      }
      keyboard.update();
      buttons.update();
    },
  };
}
