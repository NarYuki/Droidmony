import { fileIo as fs } from '@kit.CoreFileKit';
import { uiMaterial } from '@kit.ArkUI';
import { App, Apps, Door, Pack, Packs, Way, size, Started, why } from './Door';
import { Back, Card, glass, Sign, Wide } from './Glass';

/** Choosing packages, looking into them, and the installation: a sheet over all pages. */
export class Install {
  /** Files of data/ that are packages. */
  static take(f: string[]): void { AppStorage.setOrCreate('packages', f); }
  static async pick(c: UIContext): Promise<void> {
    try { const f = await Door.choose(20, ['.hap,.hsp,.app']); if (f.length === 0) { return; } AppStorage.setOrCreate('packages', f); } catch (e) { c.getPromptAction().showToast({ message: why(e as Error) }); }
  }
}
/** A package: its own icon, if it has one. */
@Component struct Parcel {
  @Prop pack: Pack; @Prop last: boolean; icon(): string[] { return this.pack.icon ?? []; }
  build() {
    Column() {
      Row({ space: 14 }) {
        if (this.icon().length > 0) { Stack() { ForEach(this.icon(), (f: string) => { Image(Door.uri(f)).width('100%').height('100%').draggable(false) }, (f: string) => f) }.width(48).height(48).borderRadius(12).clip(true) }
        else { Sign({ symbol: this.pack.error ? $r('sys.symbol.xmark_circle') : $r('sys.symbol.cube_and_arrow_down'), color: this.pack.error ? $r('app.color.warn') : $r('app.color.accent'), side: 48 }) }
        Column({ space: 2 }) {
          Text(Door.shown(this.pack.name)).fontSize(16).fontWeight(FontWeight.Medium).fontColor($r('sys.color.font_primary')).maxLines(2).textOverflow({ overflow: TextOverflow.Ellipsis }).wordBreak(WordBreak.BREAK_ALL)
          Text(this.pack.error ? this.pack.error : `${this.pack.bundle}\n${size(this.pack.size)}`).fontSize(13).fontColor($r('sys.color.font_secondary')).maxLines(4).textOverflow({ overflow: TextOverflow.Ellipsis })
        }.alignItems(HorizontalAlign.Start).layoutWeight(1)
        if (!this.pack.error && this.pack.signed) { Text($r('app.string.signed')).fontSize(11).fontWeight(FontWeight.Medium).fontColor($r('app.color.accent')).padding({ left: 8, right: 8, top: 3, bottom: 3 }).borderRadius(10).backgroundColor($r('app.color.tint')) }
      }.width('100%').constraintSize({ minHeight: 64 }).padding({ left: 16, right: 16, top: 10, bottom: 10 })
      if (!this.last) { Divider().color($r('app.color.line')).margin({ left: 78, right: 16 }) }
    }.width('100%')
  }
}
@Component export struct Installing {
  @StorageLink('packages') @Watch('look') files: string[] = []; @StorageLink('installed') installed: number = 0; @State open: boolean = false; @StorageProp('tall') tall: number = 2400; @StorageProp('wide') wide: number = 0; @State packs: Pack[] = []; @State wrong: ResourceStr = ''; @State grant: boolean = true; @State p: Way | null = null; private turn: number = 0;
  aboutToAppear(): void { Back.add(() => { if (!this.open) { return false; } if (!this.busy()) { this.open = false; } return true; }); }
  busy(): boolean { return this.p !== null && !this.p.done && !this.p.error; }
  @StorageLink('hapOffer') @Watch('onDidBuild') offer: string[] = []; private active: string[] = []; private pending: string[][] = []; private copying: boolean = false; /** The app that asks; HarmonyOS names it, not the app itself. */ @State asker: string = ''; async onDidBuild(): Promise<void> { if (this.copying || !this.offer.length) { return; } this.copying = true; const fd = Number(this.offer[0]), caller = this.offer[1], who = this.offer[3], n = Door.fresh('-package.hap'), t = this.turn;
    try { if (!caller || !who || this.active.length || this.files.length || this.pending.length || Date.now() - Number(this.offer[2]) > 15000 || !(await fs.stat(fd)).isFile()) { throw new Error(); } await fs.copyFile(fd, Door.data(n)); if (t !== this.turn) { throw new Error(); } this.asker = who; if (!AppStorage.set('packages', [n])) { throw new Error(); } this.active = [n, caller]; this.named(who); } catch (e) { if (!this.active.length) { this.asker = ''; } Door.drop(n); if (caller) { Door.context.backToCallerAbilityWithResult({ resultCode: 2 }, caller).catch(() => {}); } } finally { fs.closeSync(fd); this.copying = false; this.offer = this.offer.slice(4); } }
  async named(who: string): Promise<void> { try { const a = (await Door.ask<Apps>({ do: 'apps' })).apps.find((x: App) => x.bundle === who); if (a && a.name && a.name !== who && this.asker === who) { this.asker = `${a.name} (${who})`; } } catch (e) { /* its bundle name stays */ } }
  async look(): Promise<void> {
    if (this.active.length && this.files.length) { if (this.files[0] !== this.active[0]) { this.pending.push(this.files.slice()); this.files = [this.active[0]]; } return; }
    if (!this.files.length && (this.active.length || this.pending.length)) { const t = this.turn, resultCode = this.p?.done ? 0 : this.p?.error || this.wrong || this.packs[0]?.error ? 2 : 1; this.getUIContext().postFrameCallback({ onFrame: () => {}, onIdle: () => { if (t !== this.turn) { return; } const caller = this.active[1]; this.active = []; this.asker = ''; if (caller) { Door.context.backToCallerAbilityWithResult({ resultCode }, caller).catch(() => {}); } if (this.pending.length) { this.files = this.pending.shift()!; } } }); }
    if (this.files.length === 0) { return; } const t = ++this.turn; this.packs = []; this.wrong = ''; this.p = null; this.grant = !this.asker; this.open = true;
    try { const p = await Door.ask<Packs>({ do: 'inspect', files: this.files }, 120); if (t === this.turn) { this.packs = p.packages; } } catch (e) { if (t === this.turn) { this.wrong = why(e as Error); } }
  }
  async go(): Promise<void> {
    const good = this.files.filter((_f: string, i: number) => !this.packs[i].error); this.p = { step: 0, whole: 0, detail: '', error: '', done: false };
    try { const s = await Door.ask<Started>({ do: 'install', files: good, grant: this.grant }); while (this.busy()) { await new Promise<void>((ok) => { setTimeout(ok, 250); }); this.p = await Door.ask<Way>({ do: 'job', job: s.job }); } }
    catch (e) { this.p = { step: 0, whole: 0, detail: '', error: (e as Error).message || '?', done: false }; }
    if (this.p?.done) { this.installed++; }
  }
  leave(): void { this.turn++; for (const f of this.files) { Door.drop(f); } for (const x of this.packs) { for (const f of x.icon ?? []) { Door.drop(f); } } this.files = []; this.open = false; }

  @Builder sheet() {
    Scroll() {
      Column({ space: 14 }) {
        Text($r('app.string.install')).fontSize(22).fontWeight(FontWeight.Bold).width('100%').padding({ left: 8 })
        if (this.asker) { Text($r('app.string.asked_by', this.asker)).fontSize(14).fontColor($r('sys.color.font_secondary')).width('100%').padding({ left: 8, right: 8 }) }
        if (this.wrong) { this.said($r('sys.symbol.xmark_circle_fill'), $r('app.color.warn'), $r('app.string.failed'), this.wrong) }
        else if (this.packs.length === 0) { Column({ space: 14 }) { LoadingProgress().width(44).height(44).color($r('app.color.accent')); Text($r('app.string.reading')).fontSize(14).fontColor($r('sys.color.font_secondary')) }.padding(32) }
        else if (this.p?.done) { this.said($r('sys.symbol.checkmark_circle_fill'), $r('app.color.good'), $r('app.string.installed'), this.packs.filter((x: Pack) => !x.error).map((x: Pack) => x.bundle).join('\n')) }
        else if (this.p?.error) { this.said($r('sys.symbol.xmark_circle_fill'), $r('app.color.warn'), $r('app.string.failed'), this.p.error) }
        else {
          Card() { ForEach(this.packs, (x: Pack, i: number) => { Parcel({ pack: x, last: i === this.packs.length - 1 }) }, (x: Pack) => x.name) }
          if (this.packs.some((x: Pack) => !x.error && !x.signed)) { Text($r('app.string.unsigned')).fontSize(13).fontColor($r('sys.color.font_secondary')).width('100%').padding({ left: 8, right: 8 }) }
          if (this.wants().length > 0) {
            Card() {
              Column({ space: 6 }) { Text($r('app.string.permissions')).fontSize(14).fontWeight(FontWeight.Medium).width('100%'); Text(this.wants().join('\n')).fontSize(12).fontColor($r('sys.color.font_secondary')).width('100%').maxLines(12).textOverflow({ overflow: TextOverflow.Ellipsis }) }.padding(16)
              if (this.packs.some((x: Pack) => !x.signed)) { Row() { Text($r('app.string.grant')).fontSize(15).layoutWeight(1); Toggle({ type: ToggleType.Switch, isOn: $$this.grant }).selectedColor($r('app.color.accent')) }.width('100%').padding({ left: 16, right: 16, bottom: 14 }) }
            }
          }
          if (this.busy()) { Column({ space: 10 }) { Progress({ value: (this.p?.whole ?? 0) * 100, total: 100, type: ProgressType.Capsule }).width('100%').height(10).color($r('app.color.accent')); Text([$r('app.string.step_0'), $r('app.string.step_1'), $r('app.string.step_2'), $r('app.string.step_3')][this.p?.step ?? 0]).fontSize(13).fontColor($r('sys.color.font_secondary')) }.width('100%').padding({ left: 8, right: 8, top: 8 }) }
        }
        Row({ space: 12 }) {
          Wide({ full: true, text: this.p?.done || this.p?.error || this.wrong ? $r('app.string.close') : $r('app.string.cancel'), on: !this.busy(), tap: () => { this.open = false; } }).layoutWeight(1)
          if (!this.p && !this.wrong && this.packs.length > 0) { Wide({ full: true, text: $r('app.string.do_install'), symbol: $r('sys.symbol.cube_and_arrow_down'), strong: true, on: this.packs.some((x: Pack) => !x.error), tap: () => { this.go(); } }).layoutWeight(1) }
        }.width('100%').margin({ top: 6 })
      }.padding({ left: 16, right: 16, top: 20, bottom: 36 })
    }.scrollBar(BarState.Off).constraintSize({ maxHeight: this.getUIContext().px2vp(this.tall) * .8 })
  }
  wants(): string[] { const s = new Set<string>(); this.packs.forEach((x: Pack) => { x.permissions.forEach((y: string) => { s.add(y.replace('ohos.permission.', '')); }); }); return Array.from(s); }
  @Builder said(symbol: Resource, color: Resource, title: ResourceStr, note: ResourceStr) { Column({ space: 10 }) { SymbolGlyph(symbol).fontSize(56).fontColor([color]); Text(title).fontSize(18).fontWeight(FontWeight.Bold); Text(note).fontSize(13).fontColor($r('sys.color.font_secondary')).textAlign(TextAlign.Center).copyOption(CopyOptions.LocalDevice) }.width('100%').padding(20) }
  build() { Column().width(0).height(0).bindSheet($$this.open, this.sheet(), { height: SheetSize.FIT_CONTENT, showClose: false, dragBar: true, enableOutsideInteractive: false, preferType: this.wide > 0 ? SheetType.CENTER : SheetType.BOTTOM, backgroundColor: Color.Transparent, systemMaterial: glass(uiMaterial.ImmersiveStyle.THICK), onWillDismiss: (d: DismissSheetAction) => { if (!this.busy()) { d.dismiss(); } }, onDisappear: () => this.leave() }) }
}
