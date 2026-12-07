import { Display } from 'adv-emu/src/hw/display.js';
import { Keyboard } from 'adv-emu/src/hw/keyboard.js';
import { BOARD } from 'adv-emu/src/board/cardputer-adv.js';
import { renderKeypad } from 'adv-emu/src/ui/keypad.js';

const shifted = { '7': '&', '9': '(', '0': ')', '-': '_', '=': '+', ';': ':', ',': '<', '.': '>' };

export function mountBoard(sendKey, stop, pressPad) {
    const screen = document.getElementById('screen');
    const display = new Display(screen, BOARD.display.width, BOARD.display.height);
    document.getElementById('btn-g0').setAttribute('aria-label', 'G0 (stop)');
    document.getElementById('btn-g0').title = 'Stop';
    document.getElementById('btn-g0').addEventListener('click', stop);
    document.getElementById('btn-reset').addEventListener('click', stop);

    const keyboard = new Keyboard();
    const keypad = renderKeypad(document.getElementById('keypad'), keyboard);
    const shiftButton = document.querySelector('[data-key="shift"]');
    const functionButton = document.querySelector('[data-key="fn"]');
    const controlButton = document.querySelector('[data-key="ctrl"]');
    const alternateButton = document.querySelector('[data-key="alt"]');
    const optionButton = document.querySelector('[data-key="opt"]');
    let shift = false;
    let fn = false;
    let ctrl = false;
    let alt = false;
    let opt = false;
    function frame() {
        let consumed = false;
        for (const key of keyboard.pressedKeys().filter(key => keyboard.wasPressed(key))) {
            if (key === 'shift') shift = !shift;
            else if (key === 'fn') fn = !fn;
            else if (key === 'ctrl') ctrl = !ctrl;
            else if (key === 'alt') alt = !alt;
            else if (key === 'opt') opt = !opt;
            else if (!consumed) {
                const modifiers = (fn ? 1 : 0) | (ctrl ? 2 : 0) | (shift ? 4 : 0) | (alt ? 8 : 0) | (opt ? 16 : 0);
                const held = keyboard.pressedKeys().filter(value => /^[a-z0-9]$/.test(value));
                if (/^[a-z0-9]$/.test(key) && held.length <= 2 && pressPad(modifiers, ...held)) consumed = true;
                else if (key === 'enter') sendKey('Enter');
                else if (key === 'del') sendKey('Backspace');
                else if (key === 'space') sendKey(' ');
                else if (fn && key === ';') sendKey('ArrowUp');
                else if (fn && key === ',') sendKey('ArrowLeft');
                else if (fn && key === '/') sendKey('ArrowRight');
                else if (key.length === 1) sendKey(shift ? shifted[key] ?? key.toUpperCase() : key);
                shift = fn = ctrl = alt = opt = false;
            }
        }
        shiftButton.setAttribute('aria-pressed', String(shift));
        functionButton.setAttribute('aria-pressed', String(fn));
        controlButton.setAttribute('aria-pressed', String(ctrl));
        alternateButton.setAttribute('aria-pressed', String(alt));
        optionButton.setAttribute('aria-pressed', String(opt));
        keypad.sync();
        keyboard.update();
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
    return {
        draw(line, cursor, status, feedback) {
            display.fillScreen(0x0861);
            const print = (x, y, text, color = 0xdedb) => {
                display.setCursor(x, y);
                display.setTextColor(color);
                display.print(text);
            };
            print(8, 8, status.drone ? 'LITTLE SEED / DRONE' : 'LITTLE SEED', 0xbfed);
            if (status.drone) {
                const drone = status.drone;
                print(8, 27, `${drone.root} Hz   ${drone.mood}   ${drone.phase}`);
                print(8, 41, `SEED ${drone.seed}   ${drone.voices} VOICES`);
            } else {
                print(8, 27, status.running ? `${status.bpm} BPM   ${status.bar}.${status.beat}   PLAYING` : 'STOPPED');
                print(8, 41, `CUTOFF ${status.cutoff}${status.ramping ? ` > ${status.target}` : ''}${status.queued ? '   [QUEUED]' : ''}`);
            }
            display.drawLine(8, 55, 231, 55, 0x3a66);
            print(8, 63, '>', 0xbfed);
            const columns = 37;
            const cursorRow = Math.floor(cursor / columns);
            const firstRow = Math.max(0, cursorRow - 2);
            for (let row = firstRow; row < firstRow + 3 && row * columns < line.length; ++row) {
                const offset = row * columns;
                print(20, 63 + 11 * (row - firstRow), line.slice(offset, offset + columns), 0xffff);
            }
            const caret = 20 + (cursor % columns) * 5;
            const caretY = 72 + 11 * (cursorRow - firstRow);
            display.drawLine(caret, caretY, caret + 4, caretY, 0xbfed);
            print(8, 104, feedback.slice(0, 42));
            print(8, 118, 'ENTER run   FN+; recall   G0 stop', 0xad75);
        }
    };
}
