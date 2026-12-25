// Line icons on a 24×24 grid, drawn with a 2px round stroke: the family of all of Juanma's apps (Lucide, ISC).

const PATHS: Record<string, string> = {
  // Written by `estilo sync` (~/projects/estilo), never edited here. estilo:icons
  plus: '<path d="M 5 12 h 14"/><path d="M 12 5 v 14"/>',
  minus: '<path d="M 5 12 h 14"/>',
  back: '<path d="M 15 18 l -6 -6 l 6 -6"/>',
  up: '<path d="M 18 15 l -6 -6 l -6 6"/>',
  close: '<path d="M 18 6 L 6 18"/><path d="M 6 6 l 12 12"/>',
  more: '<path d="M 11 12 a 1 1 0 1 0 2 0 a 1 1 0 1 0 -2 0 Z"/><path d="M 11 5 a 1 1 0 1 0 2 0 a 1 1 0 1 0 -2 0 Z"/><path d="M 11 19 a 1 1 0 1 0 2 0 a 1 1 0 1 0 -2 0 Z"/>',
  list: '<path d="M 3 5 h 0.01"/><path d="M 3 12 h 0.01"/><path d="M 3 19 h 0.01"/><path d="M 8 5 h 13"/><path d="M 8 12 h 13"/><path d="M 8 19 h 13"/>',
  type: '<path d="M 12 4 v 16"/><path d="M 4 7 V 5 a 1 1 0 0 1 1 -1 h 14 a 1 1 0 0 1 1 1 v 2"/><path d="M 9 20 h 6"/>',
  highlight: '<path d="M 9 11 l -6 6 v 3 h 9 l 3 -3"/><path d="M 22 12 l -4.6 4.6 a 2 2 0 0 1 -2.8 0 l -5.2 -5.2 a 2 2 0 0 1 0 -2.8 L 14 4"/>',
  note: '<path d="M 21 9 a 2.4 2.4 0 0 0 -0.706 -1.706 l -3.588 -3.588 A 2.4 2.4 0 0 0 15 3 H 5 a 2 2 0 0 0 -2 2 v 14 a 2 2 0 0 0 2 2 h 14 a 2 2 0 0 0 2 -2 z"/><path d="M 15 3 v 5 a 1 1 0 0 0 1 1 h 5"/>',
  copy: '<path d="M 10 8 h 10 a 2 2 0 0 1 2 2 v 10 a 2 2 0 0 1 -2 2 h -10 a 2 2 0 0 1 -2 -2 v -10 a 2 2 0 0 1 2 -2 Z"/><path d="M 4 16 c -1.1 0 -2 -0.9 -2 -2 V 4 c 0 -1.1 0.9 -2 2 -2 h 10 c 1.1 0 2 0.9 2 2"/>',
  trash: '<path d="M 10 11 v 6"/><path d="M 14 11 v 6"/><path d="M 19 6 v 14 a 2 2 0 0 1 -2 2 H 7 a 2 2 0 0 1 -2 -2 V 6"/><path d="M 3 6 h 18"/><path d="M 8 6 V 4 a 2 2 0 0 1 2 -2 h 4 a 2 2 0 0 1 2 2 v 2"/>',
  headphones: '<path d="M 3 14 h 3 a 2 2 0 0 1 2 2 v 3 a 2 2 0 0 1 -2 2 H 5 a 2 2 0 0 1 -2 -2 v -7 a 9 9 0 0 1 18 0 v 7 a 2 2 0 0 1 -2 2 h -1 a 2 2 0 0 1 -2 -2 v -3 a 2 2 0 0 1 2 -2 h 3"/>',
  play: '<path d="M 9 5.5 v 13 L 19.2 12 z" fill="currentColor"/>',
  pause: '<path d="M 7.5 6 h 1 a 0.5 0.5 0 0 1 0.5 0.5 v 11 a 0.5 0.5 0 0 1 -0.5 0.5 h -1 a 0.5 0.5 0 0 1 -0.5 -0.5 v -11 a 0.5 0.5 0 0 1 0.5 -0.5 Z" fill="currentColor"/><path d="M 15.5 6 h 1 a 0.5 0.5 0 0 1 0.5 0.5 v 11 a 0.5 0.5 0 0 1 -0.5 0.5 h -1 a 0.5 0.5 0 0 1 -0.5 -0.5 v -11 a 0.5 0.5 0 0 1 0.5 -0.5 Z" fill="currentColor"/>',
  rewind: '<path d="M 3 12 a 9 9 0 1 0 9 -9 a 9.75 9.75 0 0 0 -6.74 2.74 L 3 8"/><path d="M 3 3 v 5 h 5"/>',
  forward: '<path d="M 21 12 a 9 9 0 1 1 -9 -9 c 2.52 0 4.93 1 6.74 2.74 L 21 8"/><path d="M 21 3 v 5 h -5"/>',
  prevs: '<path d="M 17.971 4.285 A 2 2 0 0 1 21 6 v 12 a 2 2 0 0 1 -3.029 1.715 l -9.997 -5.998 a 2 2 0 0 1 -0.003 -3.432 z"/><path d="M 3 20 V 4"/>',
  nexts: '<path d="M 21 4 v 16"/><path d="M 6.029 4.285 A 2 2 0 0 0 3 6 v 12 a 2 2 0 0 0 3.029 1.715 l 9.997 -5.998 a 2 2 0 0 0 0.003 -3.432 z"/>',
  book: '<path d="M 4 19.5 v -15 A 2.5 2.5 0 0 1 6.5 2 H 19 a 1 1 0 0 1 1 1 v 18 a 1 1 0 0 1 -1 1 H 6.5 a 1 1 0 0 1 0 -5 H 20"/>',
  books: '<path d="M 16 6 l 4 14"/><path d="M 12 6 v 14"/><path d="M 8 8 v 12"/><path d="M 4 4 v 16"/>',
  cloud: '<path d="M 17.5 19 H 9 a 7 7 0 1 1 6.71 -9 h 1.79 a 4.5 4.5 0 1 1 0 9"/>',
  download: '<path d="M 12 15 V 3"/><path d="M 21 15 v 4 a 2 2 0 0 1 -2 2 H 5 a 2 2 0 0 1 -2 -2 v -4"/><path d="M 7 10 l 5 5 l 5 -5"/>',
  check: '<path d="M 20 6 L 9 17 l -5 -5"/>',
  settings: '<path d="M 9.671 4.136 a 2.34 2.34 0 0 1 4.659 0 a 2.34 2.34 0 0 0 3.319 1.915 a 2.34 2.34 0 0 1 2.33 4.033 a 2.34 2.34 0 0 0 0 3.831 a 2.34 2.34 0 0 1 -2.33 4.033 a 2.34 2.34 0 0 0 -3.319 1.915 a 2.34 2.34 0 0 1 -4.659 0 a 2.34 2.34 0 0 0 -3.32 -1.915 a 2.34 2.34 0 0 1 -2.33 -4.033 a 2.34 2.34 0 0 0 0 -3.831 A 2.34 2.34 0 0 1 6.35 6.051 a 2.34 2.34 0 0 0 3.319 -1.915"/><path d="M 9 12 a 3 3 0 1 0 6 0 a 3 3 0 1 0 -6 0 Z"/>',
  search: '<path d="M 21 21 l -4.34 -4.34"/><path d="M 3 11 a 8 8 0 1 0 16 0 a 8 8 0 1 0 -16 0 Z"/>',
  sun: '<path d="M 8 12 a 4 4 0 1 0 8 0 a 4 4 0 1 0 -8 0 Z"/><path d="M 12 2 v 2"/><path d="M 12 20 v 2"/><path d="M 4.93 4.93 l 1.41 1.41"/><path d="M 17.66 17.66 l 1.41 1.41"/><path d="M 2 12 h 2"/><path d="M 20 12 h 2"/><path d="M 6.34 17.66 l -1.41 1.41"/><path d="M 19.07 4.93 l -1.41 1.41"/>',
  moon: '<path d="M 20.985 12.486 a 9 9 0 1 1 -9.473 -9.472 c 0.405 -0.022 0.617 0.46 0.402 0.803 a 6 6 0 0 0 8.268 8.268 c 0.344 -0.215 0.825 -0.004 0.803 0.401"/>',
  wave: '<path d="M 2 10 v 3"/><path d="M 6 6 v 11"/><path d="M 10 3 v 18"/><path d="M 14 8 v 7"/><path d="M 18 5 v 13"/><path d="M 22 10 v 3"/>',
  chart: '<path d="M 5 21 v -6"/><path d="M 12 21 V 3"/><path d="M 19 21 V 9"/>',
  pc: '<path d="M 4 3 h 16 a 2 2 0 0 1 2 2 v 10 a 2 2 0 0 1 -2 2 h -16 a 2 2 0 0 1 -2 -2 v -10 a 2 2 0 0 1 2 -2 Z"/><path d="M 8 21 L 16 21"/><path d="M 12 17 L 12 21"/>',
  user: '<path d="M 19 21 v -2 a 4 4 0 0 0 -4 -4 H 9 a 4 4 0 0 0 -4 4 v 2"/><path d="M 8 7 a 4 4 0 1 0 8 0 a 4 4 0 1 0 -8 0 Z"/>',
  update: '<path d="M 3 12 a 9 9 0 0 1 9 -9 a 9.75 9.75 0 0 1 6.74 2.74 L 21 8"/><path d="M 21 3 v 5 h -5"/><path d="M 21 12 a 9 9 0 0 1 -9 9 a 9.75 9.75 0 0 1 -6.74 -2.74 L 3 16"/><path d="M 8 16 H 3 v 5"/>',
  bookmark: '<path d="M 17 3 a 2 2 0 0 1 2 2 v 15 a 1 1 0 0 1 -1.496 0.868 l -4.512 -2.578 a 2 2 0 0 0 -1.984 0 l -4.512 2.578 A 1 1 0 0 1 5 20 V 5 a 2 2 0 0 1 2 -2 z"/>',
  // estilo:end
}

export function icon(name: keyof typeof PATHS | string, cls = 'ico'): SVGSVGElement {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg')
  svg.setAttribute('viewBox', '0 0 24 24')
  svg.setAttribute('class', cls)
  svg.setAttribute('fill', 'none')
  svg.setAttribute('stroke', 'currentColor')
  svg.setAttribute('stroke-width', '2')
  svg.setAttribute('stroke-linecap', 'round')
  svg.setAttribute('stroke-linejoin', 'round')
  svg.setAttribute('aria-hidden', 'true')
  svg.innerHTML = PATHS[name] ?? ''
  return svg
}
