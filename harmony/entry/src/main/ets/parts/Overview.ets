import { LengthMetrics } from '@kit.ArkUI';
import { App, Apps, Changes, Door, Hello, size, why } from './Door';
import { Card, glass, Head } from './Glass';
import { AppDetails } from './Details';
import { Face, Work } from './AppsTab';
import { Install } from './Installing';
import { Pages } from './Kinds';

/** The first page: what is done most, the apps, and the state of this HarmonyOS. */
@Component export struct Overview {
  @Prop hello: Hello; @State changed: number = 0; @State apps: App[] = []; @State one: App | null = null; @State open: boolean = false;
  @StorageProp('wide') wide: number = 0; @StorageProp('top') top: number = 0; @StorageProp('touched') @Watch('look') touched: number = 0; @StorageProp('installed') @Watch('list') installed: number = 0;
  aboutToAppear(): void { this.look(); this.list(); }
  look(): void { Door.ask<Changes>({ do: 'changes' }).then((c) => { this.changed = c.files.length; }).catch(() => { }); }
  list(): void { Door.ask<Apps>({ do: 'apps' }, 60).then((a) => { this.apps = a.apps.filter((x: App) => !x.system).slice(0, 8); }).catch(() => { }); }
  restart(): void {
    const c = this.getUIContext();
    c.showAlertDialog({ title: $r('app.string.restart'), message: $r('app.string.restart_ask'), autoCancel: true, systemMaterial: glass(),
      primaryButton: { value: $r('app.string.cancel'), action: () => { } }, secondaryButton: { value: $r('app.string.restart'), fontColor: $r('app.color.warn'), action: () => { Door.ask<Object>({ do: 'restart' }).catch((e: Error) => { c.getPromptAction().showToast({ message: why(e) }); }); } } });
  }
  @Builder act(symbol: Resource, color: Resource, name: Resource, count: number, tap: () => void) {
    Column({ space: 8 }) {
      Badge({ count: count, position: BadgePosition.RightTop, style: { badgeSize: 18, fontSize: 11, badgeColor: $r('app.color.accent') } }) { Stack() { SymbolGlyph(symbol).fontSize(24).fontColor([$r('app.color.on_badge')]) }.width(48).height(48).borderRadius(24).backgroundColor(color) }
      Text(name).fontSize(12).fontColor($r('sys.color.font_primary')).textAlign(TextAlign.Center).maxLines(2).textOverflow({ overflow: TextOverflow.Ellipsis })
    }.layoutWeight(1).padding({ left: 4, right: 4 }).clickEffect({ level: ClickEffectLevel.LIGHT }).accessibilityGroup(true).accessibilityRole(AccessibilityRoleType.BUTTON).onClick(() => tap())
  }
  @Builder sheet() { if (this.one) { AppDetails({ app: this.one, go: (p: string) => { this.open = false; Pages.folder(p); }, start: () => { if (this.one) { Work.start(this.getUIContext(), this.one); } }, remove: () => { this.open = false; if (this.one) { Work.remove(this.getUIContext(), this.one); } } }) } }
  @Builder fact(name: Resource, value: string) { Row({ space: 16 }) { Text(name).fontSize(15).fontColor($r('sys.color.font_primary')); Text(value).fontSize(14).fontColor($r('sys.color.font_secondary')).textAlign(TextAlign.End).layoutWeight(1) }.width('100%').height(44) }
  build() {
    Scroll() {
      Column({ space: 12 }) {
        Head({ title: this.hello.container, note: this.hello.system ? 'HarmonyOS ' + this.hello.system : '' })
        Card() { Row() {
          this.act($r('sys.symbol.cube_and_arrow_down'), $r('app.color.k_pack'), $r('app.string.install'), 0, () => { Install.pick(this.getUIContext()); })
          this.act($r('sys.symbol.folder_fill'), $r('app.color.k_folder'), $r('app.string.p_data'), 0, () => Pages.folder('data/app/el2/100/base'))
          this.act($r('sys.symbol.gearshape'), $r('app.color.k_text'), $r('app.string.browse'), 0, () => Pages.folder('system'))
          this.act($r('sys.symbol.arrow_counterclockwise_clock'), $r('app.color.k_table'), $r('app.string.changes'), this.changed, () => Pages.folder('', true))
        }.width('100%').padding({ left: 8, right: 8, top: 16, bottom: 14 }).alignItems(VerticalAlign.Top) }
        Flex({ direction: this.wide > 0 ? FlexDirection.Row : FlexDirection.Column, space: { main: LengthMetrics.vp(12) } }) {
          if (this.apps.length > 0) { Column() { Card() {
            Row() { Text($r('app.string.apps')).fontSize(16).fontWeight(FontWeight.Bold).fontColor($r('sys.color.font_primary')).layoutWeight(1); Text($r('app.string.all')).fontSize(14).fontColor($r('sys.color.font_secondary')); SymbolGlyph($r('sys.symbol.chevron_right')).fontSize(16).fontColor([$r('sys.color.icon_tertiary')]) }.width('100%').height(44).padding({ left: 16, right: 12 }).accessibilityGroup(true).accessibilityRole(AccessibilityRoleType.BUTTON).onClick(() => Pages.tab(1))
            Flex({ wrap: FlexWrap.Wrap }) { ForEach(this.apps, (a: App) => { Column() { Face({ app: a }) }.width('25%').clickEffect({ level: ClickEffectLevel.LIGHT }).accessibilityGroup(true).accessibilityRole(AccessibilityRoleType.BUTTON).onClick(() => { this.one = a; this.open = true; }) }, (a: App) => `${a.bundle}/${a.name}`) }.width('100%').padding({ left: 8, right: 8, bottom: 8 })
          } }.flexGrow(1).flexBasis(this.wide > 0 ? 0 : 'auto') }
          Column({ space: 12 }) {
            Card() { Column() {
              this.fact($r('app.string.free'), size(this.hello.free) + (this.hello.whole ? ' / ' + size(this.hello.whole) : ''))
              if (this.hello.whole) { Progress({ value: 100 * (1 - this.hello.free / this.hello.whole), total: 100, type: ProgressType.Linear }).width('100%').color($r('app.color.accent')).backgroundColor($r('app.color.line')).style({ strokeWidth: 6 }).margin({ bottom: 8 }) }
              this.fact($r('app.string.android'), this.hello.android); Divider().color($r('app.color.line')); this.fact($r('app.string.droidmony'), this.hello.droidmony)
            }.padding({ left: 16, right: 16, top: 4, bottom: 4 }) }
            Card() { Row({ space: 12 }) { SymbolGlyph($r('sys.symbol.power')).fontSize(22).fontColor([$r('app.color.warn')]); Text($r('app.string.restart')).fontSize(15).fontWeight(FontWeight.Medium).fontColor($r('app.color.warn')).layoutWeight(1) }.width('100%').height(50).padding({ left: 16, right: 16 }).stateStyles({ pressed: { .backgroundColor($r('app.color.line')) }, normal: { .backgroundColor(Color.Transparent) } }).accessibilityGroup(true).accessibilityRole(AccessibilityRoleType.BUTTON).onClick(() => this.restart()) }
          }.flexGrow(1).flexBasis(this.wide > 0 ? 0 : 'auto')
        }.width('100%')
      }.padding({ left: 16, right: 16, bottom: 120 }).constraintSize({ maxWidth: this.wide > 0 ? 1080 : 640 })
    }.width('100%').height('100%').align(Alignment.Top).scrollBar(BarState.Off).edgeEffect(EdgeEffect.Spring).clipContent(ContentClipMode.CONTENT_ONLY).padding({ top: this.getUIContext().px2vp(this.top) })
      .bindSheet($$this.open, this.sheet(), { height: SheetSize.FIT_CONTENT, showClose: false, dragBar: true, enableOutsideInteractive: false, backgroundColor: $r('app.color.ground') })
  }
}
