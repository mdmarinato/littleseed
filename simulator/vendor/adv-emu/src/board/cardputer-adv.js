// Board definition for the simulated display and keyboard. Check pin assignments
// and key labels against the official M5Stack documentation.
export const BOARD = {
  name: 'M5Stack Cardputer ADV',
  mcu: 'ESP32-S3',
  display: { width: 240, height: 135 },
  keyboard: { rows: 4, cols: 14, keys: 56 },
  buttons: ['G0', 'SIDE'],
};

// Physical key positions independent of the host keyboard layout.
export const KEY_LAYOUT = [
  ['`','1','2','3','4','5','6','7','8','9','0','-','=','del'],
  ['tab','q','w','e','r','t','y','u','i','o','p','[',']','\\'],
  ['fn','shift','a','s','d','f','g','h','j','k','l',';',"'",'enter'],
  ['ctrl','opt','alt','z','x','c','v','b','n','m',',','.','/','space'],
];

export const KEY_LABELS = {
  del: 'del', tab: 'tab', fn: 'fn', shift: 'Aa', ctrl: 'ctrl',
  opt: 'opt', alt: 'alt', enter: 'ok', space: ' ', '\\': '\\',
};
