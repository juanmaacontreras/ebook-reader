import 'foliate-js/view.js'
import type { Location, View } from 'foliate-js/view.js'
import { Overlayer } from 'foliate-js/overlayer.js'
import { NarrationController } from '../audio/controller'
import { bookCss, MARGIN_GAP, palette } from '../book/bookStyles'
import { chapterHeading, PageCounter } from '../book/pages'
import { sectionLabels } from '../book/manifest'
import type { Hit } from '../book/search'
import { segmentDocument, sentenceAt, type SentenceRange } from '../book/sentences'
import { loadManifest } from '../data/files'
import { kv } from '../data/db'
import { books, deviceId, highlights, positions } from '../data/store'
import { habitualPace, langOf, SessionTracker, wordIndex } from '../data/sessions'
import { readingSeconds, wordsLeft } from '../book/left'
import { isAhead, leftBehind } from '../data/places'
import { flush, onChange } from '../data/sync'
import type { Highlight, HighlightColor } from '../data/types'
import { HIGHLIGHT_COLORS } from '../data/types'
import { setBarsDark } from '../platform/theme'
import { audioManager } from '../platform'
import { allowSleep, stayAwake } from '../platform/keepAwake'
import { onPrefs, prefs } from '../settings'
import { t } from '../strings'
import { toast } from '../ui/dialog'
import { clear, h } from '../ui/dom'
import { icon } from '../ui/icons'
import { openHighlightsPanel, editHighlight, HL_VAR } from './highlights'
import { ensureEpub } from './library'
import { openNarrationSheet } from './narration'
import { playerCard, type PlayerCard } from './player'
import { openReadingSettings } from './readingSettings'
import { openSearch } from './search'
import { openToc } from './toc'

interface Annotation { value: string; color?: string; kind?: 'tts' | 'hl' | 'find'; id?: string }
// A touch counts as a tap if the finger moved at most this many px, this fast.
const TAP_SLOP = 12
const TAP_MS = 450
// While listening, the unfolded controls fold back after this long untouched.
const AUTOHIDE_MS = 4000

export async function readerScreen(root: HTMLElement, bookId: string, goBack: () => void): Promise<() => void> {
  const book = await books.get(bookId)
  if (!book) { goBack(); return () => {} }
  // Where to open: asked to the server now, while the book loads (another device
  // may have moved on since the last sync).
  const freshPos = positions.fresh(bookId)

  // ---- Shell ---------------------------------------------------------------
  const titleEl = h('b', book.title)
  const chapterEl = h('span', '')
  const headLeft = h('span.grow', '')
  const headRight = h('span.num', '')
  const footLeft = h('span.grow', '')
  const footRight = h('span.num', '')
  const stage = h('div.stage')
  const dock = h('div.bottomdock')
  // Search (the manifest loads further down).
  const manifestRef: { m: Awaited<ReturnType<typeof loadManifest>> } = { m: null }
  let goHit: (hits: Hit[], k: number) => void = () => {}
  const listenBtn = h('button.iconbtn.flat', { title: t.listen, 'aria-label': t.listen }, icon('headphones'))
  const topbar = h('div.rbar.top',
    h('button.iconbtn.flat', { 'aria-label': t.back, onclick: () => goBack() }, icon('back')),
    h('div.rtitle', titleEl, chapterEl),
    h('button.iconbtn.flat', { title: t.searchBook, 'aria-label': t.searchBook, onclick: () => openSearch(manifestRef.m, goHit) }, icon('search')),
    h('button.iconbtn.flat', { title: t.contents, 'aria-label': t.contents, onclick: () => showToc() }, icon('list')),
    h('button.iconbtn.flat', { title: t.highlights, 'aria-label': t.highlights, onclick: () => openHighlightsPanel(book.id, () => {}, cfi => void jumpTo(() => view.goTo(cfi))) }, icon('highlight')),
    h('button.iconbtn.flat', { title: t.readingSettings, 'aria-label': t.readingSettings, onclick: () => openReadingSettings() }, icon('type')),
    listenBtn)
  const headTime = h('span.num.tleft')
  let updateLeft: (at: { section: number; sentence: number }) => void = () => {}
  const findPill = h('div.findpill', { hidden: true })
  const shell = h('div.reader.chrome-off', stage, topbar, dock, findPill, h('div.rhead', headLeft, h('span.dot', '·'), headRight, h('span.dot', '·'), headTime), h('div.rfoot', footLeft, h('span.dot', '·'), footRight))
  root.replaceChildren(shell)
  const loading = h('div.empty', { style: 'margin:auto' }, h('div.spinner', { style: 'margin:0 auto 12px' }), t.downloading)
  stage.append(loading)

  // ---- Load the book and its sentence manifest -------------------------------
  let file: Blob
  try {
    file = await ensureEpub(book, f => { loading.lastChild!.textContent = `${t.downloading} ${Math.round(f * 100)}%` })
  } catch {
    clear(stage, h('div.empty', { style: 'margin:auto' }, h('b', t.openFailed), t.needDownload))
    return () => {}
  }
  const manifest = await loadManifest(book)
  const lang = manifest?.lang ?? (book.language ?? 'es').split('-')[0]
  manifestRef.m = manifest

  const view = document.createElement('foliate-view') as View
  stage.replaceChildren(view)
  await view.open(new File([file], 'book.epub', { type: 'application/epub+zip' }))
  const me = await deviceId()
  // Book pages are counted over text length: the manifest's when there is
  // one, else each section's size in the file (same unit across the book).
  const labels = sectionLabels(view.book)
  const textLen = new Map(manifest?.sections.map(s => [s.i, s.sentences.reduce((n, x) => n + x.t.length + 1, 0)]))
  const pageCounter = new PageCounter(view.book.sections.map((s, i) =>
    s.linear === 'no' ? null : manifest ? textLen.get(i) ?? 0 : s.size ?? 0))

  // ---- Styles & layout ------------------------------------------------------
  const applyPrefs = () => {
    const p = prefs()
    const pal = palette(p.bookTheme)
    shell.style.setProperty('--book-bg', pal.bg)
    shell.style.setProperty('--book-muted', pal.muted)
    setBarsDark(pal.dark)
    const r = view.renderer
    r.setAttribute('flow', p.flow)
    shell.dataset.flow = p.flow
    r.setAttribute('gap', MARGIN_GAP[p.margins])
    r.setAttribute('margin', p.flow === 'scrolled' ? '0px' : '44px')
    r.setAttribute('max-inline-size', '720px')
    r.setAttribute('max-column-count', '2')
    r.setStyles(bookCss(p))
  }
  applyPrefs()
  const offPrefs = onPrefs(applyPrefs)

  // ---- Per-section sentence ranges (same segmentation as the manifest) ------
  const segCache = new Map<number, { doc: Document; sentences: SentenceRange[] }>()
  const sentencesOf = (index: number, doc: Document) => {
    let c = segCache.get(index)
    if (!c || c.doc !== doc) { c = { doc, sentences: segmentDocument(doc, lang) }; segCache.set(index, c) }
    return c.sentences
  }
  // The section a document belongs to, from its own load event: while the next
  // section loads, the renderer already reports the new index next to the old
  // document (and can emit a relocate with that mix), which once saved the
  // start of the previous chapter as the reading position.
  const docIndex = new WeakMap<Document, number>()
  const currentDoc = () => {
    const c = view.renderer.getContents()[0]
    return c ? { ...c, index: docIndex.get(c.doc) ?? c.index } : undefined
  }

  // ---- Position -------------------------------------------------------------
  const pace = await habitualPace(langOf(book))
  const tracker = new SessionTracker(book.id, wordIndex(manifest), pace, () => narr?.rate ?? 1)
  const left = wordsLeft(manifest)
  const onHidden = () => { if (document.visibilityState === 'hidden') { tracker.interrupt(); void tracker.save() } }
  document.addEventListener('visibilitychange', onHidden)
  let lastLoc: Location | null = null
  let textLoc: Location | null = null  // last location that starts in the text
  let audioDriven = false
  let opened = false
  // The place all devices share, as far as this one knows: what it saved last,
  // or a newer place from another device (offerRemote). A move made here goes
  // whenever it differs from this one — also back to a page this device had
  // saved before another device moved on (it once didn't: going back to the
  // chapter's first page on the PC never reached the Kobo).
  let synced: { cfi: string; section: number | null; sentence: number | null } | null = null
  // Another device's newer place is known here but this one still shows an
  // older page (its "Ir" wasn't taken). Reading on from that page doesn't take
  // everyone back: only reaching past that place, or an explicit jump (TOC,
  // slider, a highlight), counts. The server applies the same rule to a device
  // that hadn't even heard of the newer place (positions.base, schema.sql).
  let behind = false
  let lastPos: { section: number; sentence: number } | null = null
  const savePosition = (section: number, sentence: number, cfi: string, how: 'read' | 'listen' = 'read') => {
    lastPos = { section, sentence }
    if (cfi === synced?.cfi) { behind = false; return }
    if (behind && !explicit && !isAhead({ section, sentence }, synced)) return
    behind = false
    synced = { cfi, section, sentence }
    void positions.save({ book_id: book.id, cfi, section, sentence, fraction: lastLoc?.fraction ?? null }, how)
  }
  // Moves this device shows but didn't decide (opening the book, "Ir"): the
  // page is shown, the place isn't claimed. Claiming it would push the top of
  // the page (a few sentences earlier) as this device's, newer than the place
  // it came from, and count the jump as reading here.
  let following = 0
  const follow = async (go: () => Promise<unknown>) => {
    following++
    try { await go() } finally { following-- }
  }
  // Jumps the reader asked for here (TOC, slider, highlights): always a decision.
  let explicit = 0
  const jumpTo = async (go: () => Promise<unknown>) => {
    explicit++
    try { await go() } finally { explicit-- }
  }

  view.addEventListener('relocate', ((e: CustomEvent<Location>) => {
    const loc = e.detail
    lastLoc = loc
    stayAwake()
    chapterEl.textContent = loc.tocItem?.label ?? ''
    updateFooter(loc)
    slider.value = String(loc.fraction ?? 0)
  }) as EventListener)

  // The reading position, from the renderer's own relocate: it runs right after
  // the view's (above, registered on open) and says why the page moved.
  // 'anchor' is the same place laid out again (window resized or re-tiled,
  // fonts, images, settings), never a move: saving it could push this device's
  // old page over a newer place from another one. Anything else (pages, swipes,
  // scrolling, TOC, slider, links) is the reader's own move.
  view.renderer.addEventListener('relocate', ((e: CustomEvent<{ reason?: string | null }>) => {
    const loc = lastLoc
    if (!loc) return
    if (audioDriven && narr?.playing) return  // while listening, the voice sets the position
    const c = currentDoc()
    if (!c || !loc.range || loc.range.startContainer.ownerDocument !== c.doc) return
    if (loc.section && loc.section.current !== c.index) return  // mid section change (see docIndex)
    // A page with no visible text (e.g. only a hidden footnote at the end of a
    // chapter) is reported as starting at the top of the section: it would read
    // as "back to sentence 0". Keep the previous position instead.
    const start = loc.range.startContainer
    if (start === c.doc.body || start === c.doc.documentElement) return
    textLoc = loc
    if (e.detail?.reason === 'anchor') return
    const sents = sentencesOf(c.index, c.doc)
    const k = sents.length ? sentenceAt(sents, loc.range.startContainer, loc.range.startOffset) : 0
    const at = { section: c.index, sentence: k }
    updateLeft(at)
    if (following) { lastPos = at; tracker.moved(at); return }
    pagesSeen.add(loc.cfi)
    if (!opened) { lastPos = at; void tracker.activity('read', at); return }
    const cfi = !sents.length ? loc.cfi
      : manifest?.sections.find(s => s.i === c.index)?.sentences[k]?.c ?? view.getCFI(c.index, sents[k].range)
    savePosition(c.index, k, cfi)
    void tracker.activity('read', at)
    // Opening a book is not reading it: "Leyendo" (and automatic narration)
    // only after a few page turns or two minutes in the book.
    if (book.status === 'to_read' && (pagesSeen.size >= 4 || Date.now() - openedAt > 120_000)) {
      book.status = 'reading'
      void books.setStatus(book.id, 'reading')
    }
    if ((loc.fraction ?? 0) > 0.995 && book.status !== 'finished') offerFinish()
  }) as EventListener)

  // Top line: the chapter and its page ("3 de 37"); bottom line: the book and
  // its page ("45 de 353"), like an e-reader. Pages exist only paginated: the
  // renderer counts screens of the current section, minus its two padding
  // pages; the book's are estimated (book/pages.ts). Scrolled: the percentage.
  let layoutKey = ''
  const pagesKey = (layout: string) => `pages:${book.sha256}:${layout}`  // a replaced EPUB starts over
  const updateFooter = (loc: Location) => {
    const r = view.renderer
    const section = loc.section?.current ?? currentDoc()?.index ?? 0
    headLeft.textContent = chapterHeading(labels, section, t.chapterWord) || (loc.tocItem?.label ?? '')
    footLeft.textContent = book.title
    if (prefs().flow !== 'paginated' || r.pages <= 2) {
      headRight.textContent = ''
      footRight.textContent = t.percentRead(Math.round((loc.fraction ?? 0) * 100))
      return
    }
    const p = prefs()
    const key = [innerWidth, innerHeight, p.font, p.fontSize, p.spacing, p.margins, p.justify].join('|')
    if (key !== layoutKey) {
      layoutKey = key
      pageCounter.reset()
      void kv.get<[number, number][]>(pagesKey(key)).then(saved => {
        if (!saved || key !== layoutKey) return
        pageCounter.restore(saved)
        if (lastLoc) updateFooter(lastLoc)
      })
    }
    const total = r.pages - 2
    const page = Math.min(Math.max(r.page, 1), total)
    if (pageCounter.measure(section, total)) void kv.set(pagesKey(key), pageCounter.measured())
    headRight.textContent = t.pageOf(page, total)
    const inBook = pageCounter.at(section, page)
    footRight.textContent = inBook ? t.pageOf(inBook.page, inBook.total) : ''
  }

  const pagesSeen = new Set<string>()
  const openedAt = Date.now()
  let offeredFinish = false
  const offerFinish = () => {
    if (offeredFinish) return
    offeredFinish = true
    toast(t.bookEnd, { label: t.bookEndYes, run: () => void books.setStatus(book.id, 'finished') }, 6000)
  }

  // ---- Highlights -----------------------------------------------------------
  let hlByCfi = new Map<string, Highlight>()
  const loadHighlights = async () => {
    const list = await highlights.forBook(book.id)
    const next = new Map(list.map(x => [x.cfi, x]))
    for (const [cfi, old] of hlByCfi) if (!next.has(cfi) || next.get(cfi)!.color !== old.color) await view.deleteAnnotation({ value: cfi })
    for (const [cfi, x] of next) if (!hlByCfi.has(cfi) || hlByCfi.get(cfi)!.color !== x.color) await view.addAnnotation({ value: cfi, color: x.color, kind: 'hl', id: x.id } as Annotation)
    hlByCfi = next
  }
  view.addEventListener('create-overlay', ((e: CustomEvent<{ index: number }>) => {
    for (const x of hlByCfi.values()) if (x.section === e.detail.index) void view.addAnnotation({ value: x.cfi, color: x.color, kind: 'hl', id: x.id } as Annotation)
    if (ttsCfi) void view.addAnnotation({ value: ttsCfi, kind: 'tts' } as Annotation)
    if (findCfi) void view.addAnnotation({ value: findCfi, kind: 'find' } as Annotation)
  }) as EventListener)
  view.addEventListener('draw-annotation', ((e: CustomEvent<{ draw: (f: unknown, o: unknown) => void; annotation: Annotation }>) => {
    const { draw, annotation } = e.detail
    if (annotation.kind === 'tts') draw(Overlayer.highlight, { color: palette(prefs().bookTheme).sentence })
    else if (annotation.kind === 'find') draw(Overlayer.highlight, { color: getComputedStyle(document.documentElement).getPropertyValue('--paused').trim() })
    else draw(Overlayer.highlight, { color: getComputedStyle(document.documentElement).getPropertyValue(HL_VAR[(annotation.color ?? 'yellow') as HighlightColor]).trim() })
  }) as EventListener)
  view.addEventListener('show-annotation', ((e: CustomEvent<{ value: string }>) => {
    const x = hlByCfi.get(e.detail.value)
    if (x) editHighlight(x)
  }) as EventListener)

  // ---- Selection → highlight bar ---------------------------------------------
  let selTimer: number | undefined
  // Scroll positions held while a touch selection is open (see "Pages flying while selecting").
  let pin: { el: Element; left: number; top: number }[] | null = null
  const pinned = new WeakSet<Element>()
  const selbar = h('div.card.selbar.hidden')
  const navrow = h('div.card.navrow')
  const slider = h('input', { type: 'range', min: '0', max: '1', step: '0.001', value: '0' }) as HTMLInputElement
  slider.oninput = () => void jumpTo(() => view.goToFraction(parseFloat(slider.value)))
  // How much is left at the reader's own speed: over the slider (chapter and
  // book) and, while reading, the chapter's minutes on the top line (option C,
  // picked 2026-11-15). Nothing while the speed in this language is unknown.
  const nleft = h('div.ninfo')
  navrow.append(nleft, slider)
  updateLeft = at => {
    const w = pace ? left(at.section, at.sentence) : null
    const chapter = w ? t.dur(readingSeconds(w.chapter, pace!)) : ''
    nleft.replaceChildren(...(w ? [h('b', t.leftChapter(chapter)), h('b', t.leftBook(t.dur(readingSeconds(w.book, pace!))))] : []))
    headTime.textContent = chapter
  }
  dock.append(selbar, navrow)

  // The toolbars the selection brought up go away with it: after picking a
  // color (or copy, or close) the page is back as it was.
  let chromeBySelection = false
  const endSelection = (sel: Selection) => {
    clearTimeout(selTimer)
    pin = null
    sel.removeAllRanges()
    selbar.classList.add('hidden')
    if (chromeBySelection) { chromeBySelection = false; setChrome(false) }
  }
  const showSelection = (doc: Document, index: number) => {
    const sel = doc.getSelection()
    const text = sel?.toString().trim() ?? ''
    if (!sel || sel.isCollapsed || !text) {
      selbar.classList.add('hidden')
      if (chromeBySelection) { chromeBySelection = false; if (chromeOn) setChrome(false) }
      return
    }
    const range = sel.getRangeAt(0).cloneRange()
    const save = async (color: HighlightColor, withNote = false) => {
      const cfi = view.getCFI(index, range)
      const chapter = manifest?.sections.find(s => s.i === index)?.label ?? lastLoc?.tocItem?.label ?? null
      endSelection(sel)
      const row = await highlights.add({ book_id: book.id, cfi, text, color, section: index, chapter })
      await loadHighlights()
      if (withNote) editHighlight(row, true)
    }
    clear(selbar,
      HIGHLIGHT_COLORS.map(c => h('button.hlswatch', { '--c': `var(${HL_VAR[c]})`, 'aria-label': `${t.highlightColor} ${c}`, onclick: () => void save(c) })),
      h('div.sep'),
      h('button.iconbtn.flat', { title: t.addNote, 'aria-label': t.addNote, onclick: () => void save('yellow', true) }, icon('note')),
      h('button.iconbtn.flat', { title: t.copy, 'aria-label': t.copy, onclick: () => { void navigator.clipboard?.writeText(text); toast(t.copied); endSelection(sel) } }, icon('copy')),
      h('div.grow'),
      h('button.iconbtn.flat', { 'aria-label': t.close, onclick: () => endSelection(sel) }, icon('close')))
    selbar.classList.remove('hidden')
    if (!playerVisible && !chromeOn) { chromeBySelection = true; setChrome(true) }
  }

  // ---- Taps: page turns, chrome, and seek-to-sentence while listening --------
  // While listening, chrome on = toolbars + the full player over the page, and
  // it folds back by itself (the player to its mini bar, which fits in the room
  // the page already leaves at the bottom) after a few seconds without a touch.
  // Picked by the user 2026-11-03: the full player covered the text and a tap in
  // the middle seeks, so nothing put it away.
  let chromeOn = false
  let hideTimer: number | undefined
  let holding = false // a finger (or the mouse button) is down on a toolbar
  const armHide = () => {
    clearTimeout(hideTimer)
    if (chromeOn && playerVisible && !holding) hideTimer = window.setTimeout(() => setChrome(false), AUTOHIDE_MS)
  }
  const setChrome = (on: boolean) => {
    chromeOn = on
    shell.classList.toggle('chrome-off', !on)
    if (on) tracker.taint()
    armHide()
  }
  const release = () => { if (holding) { holding = false; armHide() } }
  for (const bar of [topbar, dock]) {
    bar.addEventListener('pointerdown', () => { holding = true; clearTimeout(hideTimer) })
    bar.addEventListener('pointermove', e => { if (e.pointerType === 'mouse' && !holding) armHide() })
    bar.addEventListener('input', armHide)
  }
  window.addEventListener('pointerup', release, true)
  window.addEventListener('pointercancel', release, true)
  view.addEventListener('load', ((e: CustomEvent<{ doc: Document; index: number }>) => {
    const { doc, index } = e.detail
    docIndex.set(doc, index)
    sentencesOf(index, doc)
    // Selecting on a touch screen never moves the page. foliate-js drags the
    // page on every touchmove and turns it when a selection reaches past the
    // visible text; on a phone, dragging a selection handle (or the finger
    // after a long press) did both, and the pages kept flying. While there is
    // a selection, touchmove goes to the browser alone (it moves the handle),
    // and the paginator's turn-on-selection is kept for the mouse only.
    // Listeners on the window run before the paginator's on the document.
    const win = doc.defaultView!
    let lastPointer = 'mouse'
    win.addEventListener('pointerdown', (ev: PointerEvent) => { lastPointer = ev.pointerType }, true)
    win.addEventListener('touchstart', () => { lastPointer = 'touch' }, { capture: true, passive: true })
    const selecting = () => { const s = doc.getSelection(); return !!s && !s.isCollapsed }
    win.addEventListener('touchmove', (ev: TouchEvent) => { if (selecting()) ev.stopImmediatePropagation() }, { capture: true, passive: true })
    // The browser itself scrolls to keep a dragged handle in view, and here
    // scrolling is turning pages: a touch selection pins the page where it
    // started (the paginator's scroll container and the book's own document)
    // until it is dropped.
    const box = (() => { let e: Element | null = doc.defaultView?.frameElement ?? null; while (e && e.id !== 'container') e = e.parentElement; return e })()
    const scrollers = [box, doc.scrollingElement].filter((e): e is Element => !!e)
    const hold = () => { if (pin) for (const p of pin) if (p.el.scrollLeft !== p.left || p.el.scrollTop !== p.top) { p.el.scrollLeft = p.left; p.el.scrollTop = p.top } }
    if (box && !pinned.has(box)) { pinned.add(box); box.addEventListener('scroll', hold) }
    win.addEventListener('scroll', hold)
    win.addEventListener('selectionchange', (ev: Event) => {
      if (lastPointer !== 'mouse' && ev.target === doc) {
        ev.stopImmediatePropagation()
        if (!selecting()) pin = null
        else pin ??= scrollers.map(el => ({ el, left: el.scrollLeft, top: el.scrollTop }))
      } else pin = null
      clearTimeout(selTimer)
      selTimer = window.setTimeout(() => showSelection(doc, index), 250)
    }, true)
    doc.addEventListener('keydown', onKey)
    doc.addEventListener('pointerdown', stayAwake)
    // foliate-js calls preventDefault() on every touchmove to drag the page, and
    // that cancels the click: a tap with the slightest finger jitter used to do
    // nothing. Taps on touch screens are detected here from the touch events
    // (after the paginator's snap, which runs in the next frame); click stays
    // for the mouse and is ignored right after a touch tap.
    let touch: { x: number; y: number; t: number; multi: boolean } | null = null
    let touchTapAt = 0
    doc.addEventListener('touchstart', (ev: TouchEvent) => {
      const p = ev.touches[0]
      touch = ev.touches.length === 1 && p ? { x: p.clientX, y: p.clientY, t: ev.timeStamp, multi: false } : null
    }, { passive: true })
    doc.addEventListener('touchmove', (ev: TouchEvent) => { if (touch && ev.touches.length > 1) touch.multi = true }, { passive: true })
    doc.addEventListener('touchend', (ev: TouchEvent) => {
      const p = ev.changedTouches[0]
      const s = touch
      touch = null
      if (!s || !p || s.multi || ev.touches.length) return
      if (Math.hypot(p.clientX - s.x, p.clientY - s.y) > TAP_SLOP || ev.timeStamp - s.t > TAP_MS) return
      if ((ev.target as Element).closest?.('a[href]')) return
      touchTapAt = performance.now()
      const { clientX, clientY } = p
      requestAnimationFrame(() => setTimeout(() => onTap(doc, index, clientX, clientY)))
    })
    doc.addEventListener('click', (ev: MouseEvent) => {
      if (performance.now() - touchTapAt < 800) return
      if ((ev.target as Element).closest?.('a[href]')) return
      onTap(doc, index, ev.clientX, ev.clientY)
    })
  }) as EventListener)

  // A tap: page turn on the edges, seek-to-sentence in the middle while the
  // player is open, otherwise show/hide the toolbars.
  const onTap = (doc: Document, index: number, clientX: number, clientY: number) => {
    if (!doc.getSelection()?.isCollapsed) return
    const frame = doc.defaultView?.frameElement as HTMLElement | null
    const x = clientX + (frame?.getBoundingClientRect().left ?? 0) - stage.getBoundingClientRect().left
    const w = stage.clientWidth
    if (narr?.status && x > w * 0.2 && x < w * 0.8 && playerVisible) {
      // Controls unfolded: this tap only folds them, it doesn't move the voice.
      if (chromeOn) { setChrome(false); return }
      const pos = caretAt(doc, clientX, clientY)
      if (pos) {
        const k = sentenceAt(sentencesOf(index, doc), pos.node, pos.offset)
        void narr.seekSentence(index, k)
        return
      }
    }
    if (prefs().flow === 'paginated' && x < w * 0.25) void view.prev()
    else if (prefs().flow === 'paginated' && x > w * 0.75) void view.next()
    else setChrome(!chromeOn)
  }

  const onKey = (e: KeyboardEvent) => {
    if (e.key === 'ArrowLeft' || e.key === 'PageUp') void view.goLeft()
    else if (e.key === 'ArrowRight' || e.key === 'PageDown') void view.goRight()
    else if (e.key === ' ' && narr && playerVisible) { e.preventDefault(); void narr.toggle() }
    else if (e.key === 'Escape') goBack()
  }
  document.addEventListener('keydown', onKey)

  // ---- Narration / read-along -------------------------------------------------
  let narr: NarrationController | null = null
  let player: PlayerCard | null = null
  let playerVisible = false
  let ttsCfi: string | null = null

  const followSentence = async (section: number, i: number, cfi: string) => {
    audioDriven = true
    savePosition(section, i, cfi, 'listen')
    void tracker.activity('listen', { section, sentence: i })
    if (ttsCfi) await view.deleteAnnotation({ value: ttsCfi })
    ttsCfi = cfi
    const c = currentDoc()
    if (!c || c.index !== section) { await view.goTo(cfi); return }
    const range = sentencesOf(section, c.doc)[i]?.range
    await view.addAnnotation({ value: cfi, kind: 'tts' } as Annotation)
    if (range && !visible(range)) await view.renderer.scrollToAnchor(range)
  }
  const visible = (range: Range) => {
    const r = lastLoc?.range
    if (!r) return false
    try {
      return r.compareBoundaryPoints(Range.START_TO_START, range) <= 0 && r.compareBoundaryPoints(Range.END_TO_END, range) >= 0
    } catch { return false }
  }
  // Whether that sentence is on the page shown now.
  const showing = (section: number | null, sentence: number | null) => {
    const c = currentDoc()
    if (!c || section !== c.index || sentence === null) return false
    const r = sentencesOf(c.index, c.doc)[sentence]?.range
    return !!r && visible(r)
  }

  if (manifest) {
    narr = await new NarrationController(book, manifest, {
      sentence: (s, i, cfi) => void followSentence(s, i, cfi),
      status: (m, busy) => player?.setStatus(m, busy),
      // The voice stopped (here, the notification, headphones): its place goes now.
      playing: p => { player?.setPlaying(p); shell.classList.toggle('playing', p); if (!p) void flush() },
      time: (s, time, dur) => { player?.setTime(s, time, dur); if (narr?.playing) void tracker.activity('listen') },
      // Phone/tablet: the chapter has no audio and can't be requested from here:
      // a short message and the player closes (option B, picked 2026-10-22).
      missing: () => { toast(audioManager ? t.chapterNoAudioPc : t.chapterNoAudioPhone); void hidePlayer() },
      notice: m => toast(m, undefined, 6000),
    }).init()
  }

  const currentSentence = (): { section: number; sentence: number } => {
    const c = currentDoc()
    const r = textLoc?.range
    if (!c || !r || r.startContainer.ownerDocument !== c.doc) return lastPos ?? { section: manifest?.sections[0]?.i ?? 0, sentence: 0 }
    const sents = sentencesOf(c.index, c.doc)
    return { section: c.index, sentence: sents.length ? sentenceAt(sents, r.startContainer, r.startOffset) : 0 }
  }

  const showPlayer = async () => {
    if (!narr) return
    if (book.status === 'to_read') { book.status = 'reading'; void books.setStatus(book.id, 'reading') }
    if (!player) {
      player = playerCard(narr, {
        close: () => hidePlayer(),
        voice: () => openNarrationSheet(book, narr!, currentSentence().section),
        expand: () => setChrome(true),
        title: s => manifest?.sections.find(x => x.i === s)?.label ?? '',
      })
      dock.insertBefore(player.el, navrow)
    }
    navrow.classList.add('hidden')
    player.el.classList.remove('hidden')
    playerVisible = true
    shell.classList.add('listening')
    setChrome(true)
    const { section, sentence } = currentSentence()
    if (!narr.playing) await narr.start(manifest!.sections.some(s => s.i === section) ? section : nextNarratedSection(section), sentence)
  }
  const hidePlayer = async () => {
    await narr?.pause()
    audioDriven = false
    playerVisible = false
    shell.classList.remove('listening')
    clearTimeout(hideTimer)
    player?.el.classList.add('hidden')
    navrow.classList.remove('hidden')
    if (ttsCfi) { await view.deleteAnnotation({ value: ttsCfi }); ttsCfi = null }
  }
  const nextNarratedSection = (section: number) => manifest!.sections.find(s => s.i >= section)?.i ?? manifest!.sections[0].i

  listenBtn.onclick = async () => {
    if (!narr) { toast(t.openFailed); return }
    await narr.refresh()
    if (!narr.status || narr.status.state === 'purged' || !narr.readyCount()) openNarrationSheet(book, narr, currentSentence().section, audioManager ? () => void showPlayer() : undefined)
    else await showPlayer()
  }

  const showToc = () => openToc(view, narr, chapterEl.textContent ?? '', href => void jumpTo(() => view.goTo(href)))

  // ---- Search ------------------------------------------------------------------
  // The sentence found is marked on the page, and a pill stays to go on to the
  // next or the previous one until it is closed (user decision 2026-11-10).
  let findCfi: string | null = null
  const clearFind = async () => {
    findPill.hidden = true
    if (findCfi) { const c = findCfi; findCfi = null; await view.deleteAnnotation({ value: c }) }
  }
  goHit = (hits, k) => void (async () => {
    await clearFind()
    const x = hits[k]
    await jumpTo(() => view.goTo(x.cfi))
    findCfi = x.cfi
    await view.addAnnotation({ value: x.cfi, kind: 'find' } as Annotation)
    const step = (d: number) => goHit(hits, (k + d + hits.length) % hits.length)
    findPill.replaceChildren(
      h('button.iconbtn.flat', { 'aria-label': t.searchPrev, onclick: () => step(-1) }, icon('back')),
      h('span.num', t.searchOf(k + 1, hits.length)),
      h('button.iconbtn.flat.fwd', { 'aria-label': t.searchNext, onclick: () => step(1) }, icon('back')),
      h('button.iconbtn.flat', { 'aria-label': t.close, onclick: () => void clearFind() }, icon('close')))
    findPill.hidden = false
  })()

  // ---- Remote position (another device) ---------------------------------------
  // Offered once the book is open: a place that arrives while it opens is the
  // one it opens at (or, if it came too late for that, offered right after).
  const offerRemote = async () => {
    const p = await positions.get(book.id)
    if (!opened || !p || p.cfi === synced?.cfi) return
    synced = { cfi: p.cfi, section: p.section, sentence: p.sentence }
    if (p.device === me) return
    // "Ir" whenever that place isn't on this page; held back (behind) only by
    // progress made there that this device missed, never by a move back.
    const away = !showing(p.section, p.sentence)
    behind = away && leftBehind(p, lastPos)
    if (away && !(narr?.playing)) {
      toast(t.continueOther, { label: t.goThere, run: () => { behind = false; void follow(() => view.goTo(p.cfi)) } }, 6000)
    }
  }
  const offChange = onChange(changed => {
    if (changed.has('highlights')) void loadHighlights()
    if (changed.has('positions')) void offerRemote()
  })

  // ---- Open at the saved position ------------------------------------------------
  const pos = await freshPos
  if (pos) synced = { cfi: pos.cfi, section: pos.section, sentence: pos.sentence }
  await view.init({ lastLocation: pos?.cfi, showTextStart: !pos })
  opened = true
  void offerRemote()
  await loadHighlights()
  const jump = sessionStorage.getItem('jump')
  if (jump) { sessionStorage.removeItem('jump'); await jumpTo(() => view.goTo(jump)) }
  // "Escuchar" on the library's keep-reading card.
  if (sessionStorage.getItem('listen')) { sessionStorage.removeItem('listen'); listenBtn.click() }

  shell.addEventListener('pointerdown', stayAwake)
  stayAwake()

  return () => {
    allowSleep()
    void tracker.close().then(() => flush())
    document.removeEventListener('visibilitychange', onHidden)
    offPrefs()
    offChange()
    document.removeEventListener('keydown', onKey)
    clearTimeout(hideTimer)
    window.removeEventListener('pointerup', release, true)
    window.removeEventListener('pointercancel', release, true)
    void narr?.destroy()
    view.close()
    view.remove()
  }
}

function caretAt(doc: Document, x: number, y: number): { node: Node; offset: number } | null {
  const d = doc as Document & { caretPositionFromPoint?: (x: number, y: number) => { offsetNode: Node; offset: number } | null }
  if (d.caretPositionFromPoint) {
    const p = d.caretPositionFromPoint(x, y)
    return p ? { node: p.offsetNode, offset: p.offset } : null
  }
  const r = doc.caretRangeFromPoint?.(x, y)
  return r ? { node: r.startContainer, offset: r.startOffset } : null
}
