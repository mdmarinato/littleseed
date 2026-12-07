// Render the 240 × 135 display on a 2D canvas using RGB565 colors.
export const COLORS = {
  BLACK: 0x0000, WHITE: 0xffff, RED: 0xf800, GREEN: 0x07e0, BLUE: 0x001f,
  YELLOW: 0xffe0, CYAN: 0x07ff, MAGENTA: 0xf81f, ORANGE: 0xfd20, GRAY: 0x8410,
};

export function rgb565ToCss(c) {
  const r = Math.round((((c >> 11) & 0x1f) * 255) / 31);
  const g = Math.round((((c >> 5) & 0x3f) * 255) / 63);
  const b = Math.round(((c & 0x1f) * 255) / 31);
  return `rgb(${r},${g},${b})`;
}

export class Display {
  constructor(canvas, W = 240, H = 135) {
    this.W = W; this.H = H;
    canvas.width = W; canvas.height = H;
    this.ctx = canvas.getContext('2d');
    this.fg = COLORS.WHITE; this.bg = 0; this.size = 1; this.x = 0; this.y = 0;
    this.clear();
  }
  width() { return this.W; }
  height() { return this.H; }
  setColor(c) { this.fg = c; }
  setTextColor(fg, bg = 0) { this.fg = fg; this.bg = bg; }
  setTextSize(n) { this.size = Math.max(1, n | 0); }
  setCursor(x, y) { this.x = x; this.y = y; }

  _fill(c, x, y, w, h) { this.ctx.fillStyle = rgb565ToCss(c); this.ctx.fillRect(x, y, w, h); }
  fillScreen(c = 0) { this._fill(c, 0, 0, this.W, this.H); }
  clear() { this.fillScreen(0); }
  fillRect(x, y, w, h, c = this.fg) { this._fill(c, x, y, w, h); }
  drawRect(x, y, w, h, c = this.fg) {
    this._fill(c, x, y, w, 1); this._fill(c, x, y + h - 1, w, 1);
    this._fill(c, x, y, 1, h); this._fill(c, x + w - 1, y, 1, h);
  }
  drawLine(x0, y0, x1, y1, c = this.fg) {
    const ctx = this.ctx;
    ctx.strokeStyle = rgb565ToCss(c); ctx.beginPath();
    ctx.moveTo(x0 + 0.5, y0 + 0.5); ctx.lineTo(x1 + 0.5, y1 + 0.5); ctx.stroke();
  }
  fillCircle(x, y, r, c = this.fg) {
    this.ctx.fillStyle = rgb565ToCss(c); this.ctx.beginPath();
    this.ctx.arc(x, y, r, 0, Math.PI * 2); this.ctx.fill();
  }
  drawCircle(x, y, r, c = this.fg) {
    this.ctx.strokeStyle = rgb565ToCss(c); this.ctx.beginPath();
    this.ctx.arc(x, y, r, 0, Math.PI * 2); this.ctx.stroke();
  }
  print(s = '') {
    const ctx = this.ctx, px = 8 * this.size;
    ctx.font = `${px}px monospace`; ctx.textBaseline = 'top';
    for (const ch of String(s)) {
      if (ch === '\n') { this.x = 0; this.y += px + 1; continue; }
      const w = Math.ceil(ctx.measureText(ch).width);
      if (this.x + w > this.W) { this.x = 0; this.y += px + 1; }
      if (this.bg) this._fill(this.bg, this.x, this.y, w, px);
      ctx.fillStyle = rgb565ToCss(this.fg);
      ctx.fillText(ch, this.x, this.y);
      this.x += w;
    }
  }
  println(s = '') { this.print(s); this.x = 0; this.y += 8 * this.size + 1; }
}
