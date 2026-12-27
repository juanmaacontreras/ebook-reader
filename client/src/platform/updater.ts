// A newer version, offered with the card all of Juanma's apps share (~/projects/estilo, UpdateCard).
//  - Android: the card is native; this only says when to look, and in which theme.
//  - Desktop: the same card drawn here, over Tauri's updater (signed bundles, latest.json in the release).

import { registerPlugin } from '@capacitor/core'
import { APP_VERSION } from '../config'
import { t } from '../strings'
import { toast } from '../ui/dialog'
import { h } from '../ui/dom'
import { icon } from '../ui/icons'
import { isAndroid, isTauri } from '.'
import { isDark } from './theme'

const AppUpdate = registerPlugin<{ check(o: { manual: boolean; dark: boolean }): Promise<void> }>('AppUpdate')

export interface Progress { event: 'Started' | 'Progress' | 'Finished'; data?: { contentLength?: number; chunkLength?: number } }

export async function checkForUpdate(manual = false): Promise<void> {
  if (!isAndroid && !isTauri) return
  if (APP_VERSION === '0' && !manual) return  // dev build
  if (isAndroid) return AppUpdate.check({ manual, dark: isDark() })
  try {
    const { check } = await import('@tauri-apps/plugin-updater')
    const update = await check()
    if (!update) { if (manual) toast(t.upToDate(APP_VERSION)); return }
    updateCard(`v${update.version.split('.').pop()}`, async report => {
      await update.downloadAndInstall(report)
      const { relaunch } = await import('@tauri-apps/plugin-process')
      await relaunch()
    })
  } catch (e) {
    console.warn('update check failed', e)
    if (manual) toast(t.updateUnknown)
  }
}

/** The card and its steps: new, downloading, or it could not and it can be tried again. */
export function updateCard(version: string, install: (report: (p: Progress) => void) => Promise<void>): HTMLElement {
  document.querySelector('.update')?.remove()
  const title = h('b'), about = h('small')
  const close = h('button.x', { 'aria-label': t.close, onclick: () => card.remove() }, icon('close'))
  const go = h('button.go', { onclick: () => void run() })
  const card = h('div.update', { role: 'status' }, icon('download'), h('span', title, about), close, go)
  const say = (what: string, more: string, action: string | null) => {
    title.textContent = what
    about.textContent = more
    go.textContent = action ?? ''
    go.hidden = close.hidden = action === null
  }
  const run = async () => {
    let total = 0, done = 0
    const show = () => {
      const percent = total ? Math.floor(done * 100 / total) : 0
      say(t.updating, `${percent} %`, null)
      card.style.setProperty('--done', `${percent}%`)
    }
    show()
    try {
      await install(p => {
        if (p.event === 'Started') total = p.data?.contentLength ?? 0
        if (p.event === 'Progress') done += p.data?.chunkLength ?? 0
        show()
      })
    } catch (e) {
      console.warn('update failed', e)
      card.style.removeProperty('--done')
      say(t.updateFailed, t.updateFailedWhy, t.retry)
    }
  }
  say(t.updateNew, version, t.updateNow)
  document.body.append(card)
  return card
}
