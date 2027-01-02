import { Changes, Door } from './Door';
import { Head } from './Glass';
import { Known, leaf, Pages, Place, PLACES } from './Kinds';

/** Where the files begin, as in HarmonyOS' own app for them: the places, and each opens a page. */
@Component export struct FilesTab {
  @StorageProp('top') top: number = 0; @StorageLink('marks') marks: string[] = []; @StorageProp('known') known: number = 0; @StorageProp('touched') @Watch('look') touched: number = 0; @State changed: string = '';
  aboutToAppear(): void { this.look(); }
  look(): void { Door.ask<Changes>({ do: 'changes' }).then((c) => { this.changed = `${c.files.length}`; }).catch(() => { }); }
  @Builder group(n: Resource) { Text(n).fontSize(14).fontWeight(FontWeight.Medium).fontColor($r('sys.color.font_secondary')).width('100%').padding({ left: 12, top: 14, bottom: 8 }) }
  @Builder line(symbol: Resource, color: Resource, picture: string, name: ResourceStr, note: string, last: boolean, tap: () => void) {
    Column() {
      Row({ space: 14 }) {
        if (picture) { Image(Door.uri(picture)).width(28).height(28).borderRadius(7).draggable(false) } else { Stack() { SymbolGlyph(symbol).fontSize(16).fontColor([$r('app.color.on_badge')]) }.width(28).height(28).borderRadius(14).backgroundColor(color) }
        Text(name).fontSize(15).fontWeight(FontWeight.Medium).fontColor($r('sys.color.font_primary')).maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis }).layoutWeight(1)
        if (note) { Text(note).fontSize(14).fontColor($r('sys.color.font_secondary')) }
        SymbolGlyph($r('sys.symbol.chevron_right')).fontSize(18).fontColor([$r('sys.color.icon_tertiary')]).margin({ left: -8 })
      }.width('100%').height(48).padding({ left: 14, right: 10 })
      if (!last) { Divider().color($r('app.color.line')).margin({ left: 56, right: 14 }) }
    }.width('100%').stateStyles({ pressed: { .backgroundColor($r('app.color.line')) }, normal: { .backgroundColor(Color.Transparent) } }).hoverEffect(HoverEffect.Highlight).accessibilityGroup(true).accessibilityRole(AccessibilityRoleType.BUTTON).onClick(() => tap())
  }
  build() {
    Scroll() { Column() {
      Head({ title: $r('app.string.files') })
      if (this.marks.length > 0) { this.group($r('app.string.marks')); Column() { ForEach(this.marks, (p: string, i: number) => { this.line($r('sys.symbol.star_fill'), $r('app.color.k_pack'), Known.of(leaf(p))?.icon ?? '', leaf(p) ? (Known.of(leaf(p))?.name ?? leaf(p)) : '/', '', i === this.marks.length - 1, () => Pages.folder(p)) }, (p: string, i: number) => `${this.known}/${p}/${i === this.marks.length - 1}`) }.card() }
      this.group($r('app.string.places'))
      Column() { ForEach(PLACES, (p: Place, i: number) => { this.line(p.symbol, p.color, '', p.name, '', i === PLACES.length - 1, () => Pages.folder(p.path)) }, (p: Place) => p.path) }.card()
      Column() { ForEach([this.changed], (n: string) => { this.line($r('sys.symbol.arrow_counterclockwise_clock'), $r('app.color.k_table'), '', $r('app.string.changes'), n, true, () => Pages.folder('', true)) }, (n: string) => n) }.card().margin({ top: 14 })
    }.padding({ left: 16, right: 16, bottom: 140 }).constraintSize({ maxWidth: 720 }) }.width('100%').height('100%').align(Alignment.Top).scrollBar(BarState.Off).edgeEffect(EdgeEffect.Spring).clipContent(ContentClipMode.CONTENT_ONLY).padding({ top: this.getUIContext().px2vp(this.top) })
  }
}
@Extend(Column) function card() { .width('100%').borderRadius(24).clip(true).backgroundColor($r('app.color.card')) }
