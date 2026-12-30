// "Resumen": reading and listening stats, from the synced reading sessions
// (data/sessions.ts) — today and the last sitting first, then time per period, the
// open books, finished ones, pace, a year calendar, when and on what device, and a line per book.

import { local } from '../data/files'
import { dayKey, fmtDate, loadStats, periodBuckets, periodTotal, setGoal, splitTotal, type Bucket, type LangPace, type Period, type Sitting, type Split, type Stats } from '../data/stats'
import type { Book, DeviceKind } from '../data/types'
import { onChange } from '../data/sync'
import { t } from '../strings'
import { openDialog, segmented } from '../ui/dialog'
import { clear, h } from '../ui/dom'
import { icon } from '../ui/icons'

const PERIODS: [Period, string][] = [['week', t.periodWeek], ['month', t.periodMonth], ['year', t.periodYear]]
const NOW_LABEL: Record<Period, string> = { week: t.thisWeek, month: t.thisMonth, year: t.thisYear }
const DEVICE_LABEL: Record<DeviceKind, string> = { phone: t.devicePhone, tablet: t.deviceTablet, pc: t.devicePc, ereader: t.deviceEreader, paper: t.devicePaper }
const rateLabel = (r: number) => `${String(r).replace('.', ',')}×`

export function statsScreen(root: HTMLElement, openBook: (id: string) => void, goBack: () => void): () => void {
  const body = h('div.stats-body')
  root.replaceChildren(h('div.wrap.stats',
    h('div.hd',
      h('button.iconbtn', { 'aria-label': t.back, onclick: () => goBack() }, icon('back')),
      h('div', h('div.title', t.stats)),
      h('div.spacer')),
    body))

  let period: Period = 'week'
  let paceLang: string | null = null

  async function render() {
    const st = await loadStats()
    if (st.empty) { clear(body, h('div.empty', h('b', t.statsEmpty), t.statsEmptyHint)); return }
    const rerender = () => void render()

    // ---- Cards ---------------------------------------------------------------
    const todayCard = () => {
      const last = st.sittings[0] as Sitting | undefined
      return h('div.card.scard.span2',
        h('div.eyebrow', t.today),
        h('div.hero.num', t.dur(ofDay(st, new Date()))),
        last ? [h('div.lasthd', h('b', t.lastSitting), h('button.linkbtn', { onclick: () => sittingsDialog(st, openBook) }, t.allSittings)),
          sittingRow(st, last, `${dayName(last.start)}, ${hours(last)}`, openBook)] : null)
    }
    const split = (now: Split) => now.listen ? h('div.split',
      h('span', h('i.sw.read'), `${t.readLabel} ${t.dur(now.read)}`),
      h('span', h('i.sw.listen'), `${t.listenLabel} ${t.dur(now.listen)}`)) : null
    const timeCard = () => {
      const now = periodTotal(st, period)
      return h('div.card.scard.span2',
        segmented(PERIODS, period, v => { period = v; rerender() }, 'small'),
        h('div.eyebrow', NOW_LABEL[period]),
        h('div.hero.num', t.dur(splitTotal(now))),
        split(now),
        bars(periodBuckets(st, period)))
    }
    const cards = {
      calendar: () => h('div.card.scard.span2', h('div.cardhd', h('b', t.calendar)), calendar(st)),
      finished: () => {
        const year = new Date().getFullYear()
        const n = st.finished.length
        return h('div.card.scard',
          h('div.cardhd', h('b', t.finishedBooks), h('button.linkbtn', { onclick: () => goalDialog(st.goal, rerender) }, st.goal ? t.goalOf(st.goal) : t.setGoal)),
          h('div.big.num', t.finishedCount(n, year)),
          st.goal ? h('div.track', h('div.fill', { style: `width:${Math.min(100, Math.round(100 * n / st.goal))}%` })) : null,
          n ? h('div.covers', st.finished.slice(0, 12).map(b => cover(b, () => openBook(b.id)))) : null)
      },
      pace: () => paceCard(st, paceLang, l => { paceLang = l; rerender() }),
      reading: () => st.reading.length ? h('div.card.scard.span2',
        h('div.cardhd', h('b', t.readingNow)),
        st.reading.map(x => h('div.lrow', { onclick: () => openBook(x.book.id) },
          cover(x.book), h('div.mid', h('div.bt', x.book.title),
            h('div.track', h('div.fill', { style: `width:${Math.round(100 * x.fraction)}%` })),
            h('div.ba.ends', h('span', x.seconds ? t.readSoFar(t.dur(x.seconds)) : ''), h('span', x.left !== null ? t.leftToRead(t.durShort(x.left)) : '')))))) : null,
      when: () => h('div.card.scard', h('div.cardhd', h('b', t.whenTitle)), hoursChart(st.hours)),
      devices: () => {
        const sum = st.devices.reduce((a, [, s]) => a + s, 0) || 1
        return h('div.card.scard.span2', h('div.cardhd', h('b', t.devices)),
          st.devices.map(([k, s]) => h('div.drow',
            h('span.dl', DEVICE_LABEL[k]),
            h('div.dtrack', h('div.dfill', { style: `width:${Math.round(100 * s / sum)}%` })),
            h('span.dv.num', `${Math.round(100 * s / sum)}%`))))
      },
      perBook: () => h('div.card.scard.span2', h('div.cardhd', h('b', t.perBook)),
        st.perBook.map(x => {
          const fin = x.book.status === 'finished' && x.book.finished_at ? new Date(x.book.finished_at) : null
          const days = fin && x.first ? Math.max(1, Math.round((dayStart(fin) - dayStart(x.first)) / 86400e3) + 1) : null
          const line1 = [x.first ? t.started(fmtDate(x.first)) : null, fin ? t.finishedOn(fmtDate(fin)) : null, days ? t.inDays(days) : null].filter(Boolean).join(', ')
          const line2 = [x.seconds ? t.dur(x.seconds) : null, x.wpm ? t.wpmShort(x.wpm) : null, x.highlights ? t.highlightsN(x.highlights) : null, x.notes ? t.notesN(x.notes) : null].filter(Boolean).join(' · ')
          return h('div.lrow', { onclick: () => openBook(x.book.id) },
            cover(x.book), h('div.mid', h('div.bt', x.book.title), line1 ? h('div.ba', line1) : null, line2 ? h('div.ba', line2) : null))
        })),
    }

    // One column of cards, two on wide screens. Today and the last sitting on top
    // (option A, picked 2026-12-29 over a diary and one switch for every period).
    clear(body, h('div.sgrid', todayCard(), timeCard(), cards.reading(), cards.finished(), cards.when(), cards.pace(), cards.calendar(), cards.devices(), cards.perBook()))
    const cal = body.querySelector('.cal')
    if (cal) cal.scrollLeft = cal.scrollWidth
  }

  const off = onChange(changed => { if (changed.has('sessions') || changed.has('books')) void render() })
  void render()
  return () => off()
}

const ofDay = (st: Stats, d: Date) => splitTotal(st.daily.get(dayKey(d)) ?? { read: 0, listen: 0 })
const clock = (d: Date) => `${d.getHours()}:${String(d.getMinutes()).padStart(2, '0')}`
const hours = (x: Sitting) => [t.fromTo(clock(x.start), clock(x.end)), x.device && DEVICE_LABEL[x.device]].filter(Boolean).join(' · ')
function dayName(d: Date): string {
  const ago = Math.round((dayStart(new Date()) - dayStart(d)) / 86400e3)
  return ago <= 0 ? t.today : ago === 1 ? t.yesterday : ago < 7 ? t.weekday(d) : fmtDate(d)
}

function sittingRow(st: Stats, x: Sitting, when: string, openBook: (id: string) => void): HTMLElement {
  const b = st.perBook.find(p => p.book.id === x.book)?.book, title = b?.title ?? x.title ?? ''
  return h('div.lrow' + (b ? '' : '.still'), b ? { onclick: () => openBook(b.id) } : {},
    b ? cover(b) : h('div.cover.mini', h('div.ph', h('b', title))),
    h('div.mid', h('div.bt', title), h('div.ba', when)), h('div.rt.num', t.dur(x.seconds)))
}

// Every sitting, day by day; twenty days at a time.
function sittingsDialog(st: Stats, openBook: (id: string) => void): void {
  openDialog(t.sittings, (body, close) => {
    const days = new Map<string, Sitting[]>()
    for (const x of st.sittings) { const k = dayKey(x.start); days.set(k, [...(days.get(k) ?? []), x]) }
    const all = [...days.values()], list = h('div.sittings')
    const more = h('button.btn.small.ghost', { onclick: () => show() }, t.olderSittings)
    let shown = 0
    const show = () => {
      for (const xs of all.slice(shown, shown + 20)) list.append(
        h('div.dayhd', h('b', dayName(xs[0].start)), h('span.num', t.dur(ofDay(st, xs[0].start)))),
        ...xs.map(x => sittingRow(st, x, hours(x).replace(/^./, c => c.toUpperCase()), id => { close(); openBook(id) })))
      shown += 20
      more.hidden = shown >= all.length
    }
    show()
    body.append(list, h('div.dbtns', more))
  })
}

const dayStart = (d: Date) => new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime()

function cover(b: Book, onclick?: () => void): HTMLElement {
  const el = h('div.cover.mini', onclick ? { onclick } : {})
  void local.get(`cover:${b.id}`).then(blob => {
    if (blob) el.prepend(h('img', { src: URL.createObjectURL(blob), alt: b.title }))
    else el.append(h('div.ph', h('b', b.title)))
  })
  return el
}

// Stacked bars (read below, listen above), one per day or month. The top
// gridline carries the scale; hover/long-press shows the exact values.
function bars(buckets: Bucket[]): HTMLElement {
  const max = Math.max(...buckets.map(splitTotal), 60)
  const step = niceStep(max)
  const top = Math.ceil(max / step) * step
  return h('div.bars',
    h('div.grid', h('span.num', t.durShort(top)), h('i')),
    h('div.cols', buckets.map(b => h('div.col' + (b.current ? '.cur' : ''), { title: `${b.title}: ${t.readLabel} ${t.dur(b.read)} · ${t.listenLabel} ${t.dur(b.listen)}` },
      h('div.stack',
        b.listen ? h('div.seg.listen', { style: `height:${100 * b.listen / top}%` }) : null,
        b.read ? h('div.seg.read', { style: `height:${100 * b.read / top}%` }) : null),
      h('span.lbl', b.label)))))
}

// Reading speed: now and usually (option B, picked 2026-12-30 over the first beside "Hoy"), where it usually falls and how much
// reading is behind it, how it compares with before, its evolution (one point
// per week, or per month after half a year) and the speed on each device.
// A line on a steady scale over the usual range (option A, picked 2026-11-15
// over one dot per session; the line itself was picked 2026-10-22 over bars
// and a sparkline). The scale doesn't hug the data: a week 10 wpm up is noise.
function paceCard(st: Stats, lang: string | null, setLang: (l: string) => void): HTMLElement {
  const all = st.pace.read
  const p = all.find(x => x.lang === lang) ?? all[0] as LangPace | undefined
  const listen = h('div.plisten', h('i.sw.listen'),
    h('div', h('span', t.listeningPace), h('b', st.pace.listen ? t.wpm(st.pace.listen) : t.notEnough), h('small', t.atRate(rateLabel(st.rate)))))
  const head = h('div.cardhd', h('b', t.pace),
    p && all.length > 1 ? segmented(all.map(x => [x.lang, t.langName(x.lang)] as [string, string]), p.lang, setLang, 'small.mini') : null)
  if (!p || !p.now) return h('div.card.scard.span2', head, h('div.pempty', t.notEnoughPace), listen)
  const pct = p.before ? Math.round(100 * (p.now - p.before) / p.before) : null
  const delta = pct !== null ? h('div.delta' + (pct > 0 ? '.up' : ''), t.paceDelta(pct, p.beforeKind)) : null
  const speed = (name: string, n: number, over: string) =>
    h('div', h('div.eyebrow', name), h('div.phero', h('span.hero.num', String(n)), h('span.unit', t.wpmShort(n).replace(/^\d+ /, ''))), h('small', over))
  const hero = p.lately
    ? h('div.ptwo', speed(t.paceNow, p.lately, t.paceNowOver), speed(t.paceUsual, p.now, t.paceUsualOver(p.days)))
    : h('div.phero', h('span.hero.num', String(p.now)), h('span.unit', t.wpm(p.now).replace(/^\d+ /, '')))
  const sub = h('div.psub', [p.spread ? t.paceSpread(p.spread[0], p.spread[1]) : null, t.paceBasis(t.dur(p.basis))].filter(Boolean).join(' · '))
  const devices = p.devices.length > 1 ? h('div.pdevs', p.devices.map(d =>
    h('div', h('span', DEVICE_LABEL[d.kind]), h('b.num', String(d.wpm), h('small', t.wpmShort(d.wpm).replace(/^\d+/, '')))))) : null
  const chart = p.series.length > 1
    ? [h('div.ptrend', p.monthly ? t.paceMonthly : t.paceWeekly, p.spread ? h('span.pkey', h('i'), t.paceBand) : null), paceChart(p)] : null
  return h('div.card.scard.span2', head, hero, sub, delta, chart, devices, listen)
}

function paceChart(p: LangPace): HTMLElement {
  const W = 600, H = 150, n = p.series.length
  const vals = [...p.series.map(x => x.wpm), ...(p.spread ?? []), p.now!]
  const lo = Math.floor(Math.min(...vals, p.now! * 0.7) / 10) * 10, hi = Math.ceil(Math.max(...vals, p.now! * 1.3) / 10) * 10
  const X = (i: number) => 10 + i * (W - 20) / (n - 1)
  const Y = (w: number) => H * (1 - (w - lo) / (hi - lo))
  const pc = (v: number, of: number) => `${(100 * v / of).toFixed(2)}%`
  const ns = 'http://www.w3.org/2000/svg'
  const svg = document.createElementNS(ns, 'svg')
  svg.setAttribute('viewBox', `0 0 ${W} ${H}`)
  svg.setAttribute('preserveAspectRatio', 'none')
  svg.classList.add('pline')
  const path = document.createElementNS(ns, 'path')
  path.setAttribute('d', p.series.map((x, i) => `${i ? 'L' : 'M'}${X(i).toFixed(1)},${Y(x.wpm).toFixed(1)}`).join(''))
  path.setAttribute('vector-effect', 'non-scaling-stroke')
  svg.append(path)
  const fmt = (x: LangPace['series'][number]) =>
    `${p.monthly ? fmtDate(x.start).split(' ')[1] : t.weekOf(fmtDate(x.start))}: ${t.wpmShort(x.wpm)} (${t.dur(x.minutes * 60)})`
  return h('div.pchart',
    h('div.paxis', h('span.num', String(hi)), h('span.num', String(Math.round((hi + lo) / 2))), h('span.num', String(lo))),
    h('div.pplot',
      p.spread ? h('div.pband', { style: `top:${pc(Y(p.spread[1]), H)};height:${pc(Y(p.spread[0]) - Y(p.spread[1]), H)}` }) : null,
      h('div.pnow', { style: `top:${pc(Y(p.now!), H)}` }),
      svg,
      h('div.pdots', p.series.map((x, i) => h('i', { style: `left:${pc(X(i), W)};top:${pc(Y(x.wpm), H)}`, title: fmt(x) })))),
    h('div.pxl', h('span', fmtDate(p.series[0].start)), h('span', fmtDate(p.series[n - 1].start))))
}

function niceStep(max: number): number {
  for (const s of [15 * 60, 30 * 60, 3600, 2 * 3600, 5 * 3600, 10 * 3600, 20 * 3600, 50 * 3600]) if (max / s <= 4) return s
  return 100 * 3600
}

// GitHub-style year: one column per week (Monday on top), darker = more time.
function calendar(st: Stats): HTMLElement {
  const today = new Date()
  const start = new Date(today.getFullYear(), today.getMonth(), today.getDate() - 7 * 52)
  start.setDate(start.getDate() - (start.getDay() + 6) % 7)
  const vals = [...st.daily.values()].map(splitTotal).filter(v => v > 0).sort((a, b) => a - b)
  const q = (f: number) => vals[Math.floor(f * (vals.length - 1))] ?? 0
  const cuts = [q(0.25), q(0.5), q(0.75)]
  const level = (s: number) => s <= 0 ? 0 : s <= cuts[0] ? 1 : s <= cuts[1] ? 2 : s <= cuts[2] ? 3 : 4
  const cells: HTMLElement[] = []
  const months: HTMLElement[] = []
  let lastMonth = -1
  for (let d = new Date(start), i = 0; d <= today; d.setDate(d.getDate() + 1), i++) {
    const s = splitTotal(st.daily.get(dayKey(d)) ?? { read: 0, listen: 0 })
    cells.push(h('i.l' + level(s), { title: `${fmtDate(d)}: ${t.dur(s)}` }))
    if (i % 7 === 0 && d.getMonth() !== lastMonth) {
      lastMonth = d.getMonth()
      months.push(h('span', { style: `grid-column:${i / 7 + 1}` }, fmtDate(d).split(' ')[1]))
    }
  }
  return h('div.calwrap',
    h('div.cal', h('div.months', months), h('div.cells', cells)),
    h('div.calkey', t.calendarLess, ...[0, 1, 2, 3, 4].map(l => h('i.l' + l)), t.calendarMore))
}

function hoursChart(hours: number[]): HTMLElement {
  const max = Math.max(...hours, 1)
  // The busiest 3-hour window, for the sentence on top.
  let best = 0
  for (let i = 0; i < 24; i++) if (hours[i] + hours[(i + 1) % 24] + hours[(i + 2) % 24] > hours[best] + hours[(best + 1) % 24] + hours[(best + 2) % 24]) best = i
  return h('div',
    h('div.peak', t.peakHour(best, best + 3 > 24 ? best - 21 : best + 3)),
    h('div.hours', hours.map((s, i) => h('div.hcol' + (i >= best && i < best + 3 ? '.peakc' : ''), { title: `${i}–${i + 1} h: ${t.dur(s)}` },
      h('div.hbar', { style: `height:${Math.max(s ? 4 : 0, 100 * s / max)}%` })))),
    h('div.hlabels', ['0', '6', '12', '18', '24'].map(x => h('span', x))))
}

function goalDialog(goal: number | null, done: () => void): void {
  openDialog(t.goalTitle, (body, close) => {
    const input = h('input.field.num', { type: 'number', min: '1', max: '365', value: goal ? String(goal) : '', inputmode: 'numeric', 'aria-label': t.goalTitle }) as HTMLInputElement
    const save = async () => {
      const n = parseInt(input.value, 10)
      await setGoal(n > 0 ? n : null)
      close()
      done()
    }
    body.append(h('p.ghint', t.goalHint), input,
      h('div.dbtns',
        h('button.btn.small.ghost', { onclick: () => close() }, t.cancel),
        h('button.btn.small.primary', { onclick: () => void save() }, t.save)))
    input.addEventListener('keydown', e => { if (e.key === 'Enter') void save() })
    setTimeout(() => input.focus(), 50)
  })
}
