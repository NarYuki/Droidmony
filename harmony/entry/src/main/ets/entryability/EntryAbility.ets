import { UIAbility } from '@kit.AbilityKit';
import { window } from '@kit.ArkUI';

/** The window reaches under the system's bars; how much they cover is kept for the pages. */
export default class EntryAbility extends UIAbility {
  onCreate(): void { this.onNewWant(); } onNewWant(): void { const w = this.lastRequestWant, fd = w.fds?.installHap, k = 'hapOffer'; if (fd !== undefined && fd >= 0) { AppStorage.setOrCreate(k, (AppStorage.get<string[]>(k) ?? []).concat(String(fd), w.action === 'moe.n4tsu.ash.action.INSTALL_HAP_FD' ? String(w.parameters?.['ohos.extra.param.key.callerRequestCode'] || '') : '', String(Date.now()), String(w.parameters?.['ohos.aafwk.param.callerBundleName'] || ''))); } }
  onWindowStageCreate(stage: window.WindowStage): void {
    const w = stage.getMainWindowSync();
    const keep = (): void => {
      const top = w.getWindowAvoidArea(window.AvoidAreaType.TYPE_SYSTEM).topRect.height;
      const below = w.getWindowAvoidArea(window.AvoidAreaType.TYPE_NAVIGATION_INDICATOR).bottomRect.height;
      AppStorage.setOrCreate('top', top); AppStorage.setOrCreate('below', below); AppStorage.setOrCreate('tall', w.getWindowProperties().windowRect.height);
    };
    stage.loadContent('pages/Index', () => { w.setWindowLayoutFullScreen(true).then(keep, keep); });
    w.on('avoidAreaChange', keep); w.on('windowSizeChange', keep);
  }
}
