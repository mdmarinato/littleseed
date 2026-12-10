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
    document.getElementById('btn-reset').addEventListener('click', () => location.reload());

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
                const held = keyboard.pressedKeys().filter(value => /^[a-z0-9=-]$/.test(value));
                if (/^[a-z0-9=-]$/.test(key) && held.length <= 2 && pressPad(modifiers, ...held)) consumed = true;
                else if (key === 'enter') sendKey('Enter');
                else if (key === 'tab') sendKey('Tab');
                else if (key === 'del') sendKey('Backspace');
                else if (key === 'space') sendKey(' ');
                else if (fn && key === ';') sendKey('ArrowUp');
                else if (fn && key === '.') sendKey('ArrowDown');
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
            const promptY = 8;
            const inputX = 18;
            print(8, promptY, '>', 0xbfed);
            const columns = 36;
            const cursorRow = Math.floor(cursor / columns);
            const firstRow = Math.max(0, cursorRow - 2);
            for (let row = firstRow; row < firstRow + 3 && row * columns < line.length; ++row) {
                const offset = row * columns;
                print(inputX, promptY + 11 * (row - firstRow), line.slice(offset, offset + columns), 0xffff);
            }
            const caret = inputX + (cursor % columns) * 5;
            const caretY = promptY + 9 + 11 * (cursorRow - firstRow);
            display.drawLine(caret, caretY, caret + 4, caretY, 0xbfed);
            if (feedback) print(8, promptY + 38, feedback.slice(0, 37), 0xad75);
            const tracks = status.mixer?.channels ?? [];
            if (status.mixer) {
                print(8, 72, `${status.bpm} BPM  Master ${status.mixer.masterLevel}%  ${status.softClip ? 'Soft clip' : 'Hard clip'}`);
            }
            if (status.running || status.paused) {
                tracks.forEach((track, index) => print(8 + (index % 2) * 116, 86 + Math.floor(index / 2) * 10,
                    `${track.name}${track.trackId || ''}${track.transport === 1 ? ' Paused' : track.transport === 2 ? ' Stopped' : track.performanceTarget === 0 ? ' Muted' : ''}`));
                let row = tracks.length;
                if (status.drone || status.droneTrack) {
                    print(8 + (row % 2) * 116, 86 + Math.floor(row / 2) * 10,
                        `${status.droneTrack ? 'drone1' : 'Drone'} ${status.droneTransport === 1 ? 'Paused' :
                            status.droneTransport === 2 ? 'Stopped' : status.droneMuted ? 'Muted' : 'Playing'}`);
                    ++row;
                }
                if (status.extraDroneState) {
                    print(8 + (row % 2) * 116, 86 + Math.floor(row / 2) * 10,
                        `drone2 ${['', 'Playing', 'Paused', 'Stopped', 'Muted'][status.extraDroneState]}`);
                    ++row;
                }
                if (row < 10) print(row === 9 ? 120 : 8, 126,
                    status.paused ? 'Paused' : `Bar ${status.bar} Beat ${status.beat}`);
            }
        }
    };
}
