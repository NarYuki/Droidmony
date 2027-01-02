import { HdsNavigationMenuItemOptions, TextStyleMode } from '@kit.UIDesignKit';
import { SymbolGlyphModifier, uiMaterial } from '@kit.ArkUI';

/** HarmonyOS' immersive material. Where a device has none, the plain colour below it stays. */
export function glass(style: uiMaterial.ImmersiveStyle = uiMaterial.ImmersiveStyle.THIN, touch: boolean = false, color?: ResourceColor): uiMaterial.Material | undefined {
  return uiMaterial.isImmersiveMaterialSupported() ? new uiMaterial.ImmersiveMaterial({ style: style, interactive: touch, applyShadow: touch, materialColor: color, lightEffect: touch ? {} : null }) : undefined;
}
/** What lies below the glass: nothing, so that it lets through what is behind it; a plain colour where there is none. */
export function under(c: Resource): ResourceColor { return uiMaterial.isImmersiveMaterialSupported() ? Color.Transparent : c; }

@Component export struct Card {
  @BuilderParam content: () => void;
  build() { Column() { this.content() }.width('100%').borderRadius(24).clip(true).backgroundColor($r('app.color.card')) }
}

/** A picture on a coloured square. */
@Component export struct Sign {
  @Prop symbol: Resource = $r('sys.symbol.folder'); @Prop color: ResourceColor = $r('app.color.accent'); @Prop side: number = 40;
  build() { Stack() { SymbolGlyph(this.symbol).fontSize(this.side * .55).fontColor([$r('app.color.on_badge')]) }.width(this.side).height(this.side).borderRadius(this.side * .3).backgroundColor(this.color) }
}
/** What a page shows when it has nothing to list. */
@Component export struct Empty {
  @Prop symbol: Resource = $r('sys.symbol.folder'); @Prop text: ResourceStr = '';
  build() { Column({ space: 14 }) { SymbolGlyph(this.symbol).fontSize(56).fontColor([$r('sys.color.icon_tertiary')]); Text(this.text).fontSize(15).fontColor($r('sys.color.font_secondary')).textAlign(TextAlign.Center) }.width('100%').padding({ left: 32, right: 32, top: 96 }) }
}
/** A button of the bar for several files. */
@Component export struct Tool {
  @Prop symbol: Resource = $r('sys.symbol.folder'); @Prop name: ResourceStr = ''; @Prop on: boolean = true; @Prop bad: boolean = false; tap: () => void = () => { };
  build() { Column({ space: 3 }) { SymbolGlyph(this.symbol).fontSize(24).fontColor([this.bad ? $r('app.color.warn') : $r('sys.color.icon_primary')]); Text(this.name).fontSize(11).fontColor(this.bad ? $r('app.color.warn') : $r('sys.color.font_primary')).maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis }) }.layoutWeight(1).height(52).justifyContent(FlexAlign.Center).opacity(this.on ? 1 : .35).clickEffect({ level: ClickEffectLevel.LIGHT }).accessibilityGroup(true).accessibilityRole(AccessibilityRoleType.BUTTON).onClick(() => { if (this.on) { this.tap(); } }) }
}

/** A line of a card. */
@Component export struct Item {
  @Prop symbol: Resource = $r('sys.symbol.folder'); @Prop picture: string = ''; @Prop title: ResourceStr = ''; @Prop note: ResourceStr = ''; @Prop mark: ResourceStr = ''; @Prop more: boolean = false; @Prop last: boolean = true; @Prop color: ResourceColor = $r('app.color.accent');
  tap?: () => void; hold?: () => void;
  build() {
    Column() {
      Row({ space: 14 }) {
        if (this.picture) { Image(this.picture).width(32).height(32).borderRadius(8).draggable(false) }
        else { Sign({ symbol: this.symbol, color: this.color, side: 32 }) }
        Column({ space: 1 }) {
          Text(this.title).fontSize(15).fontWeight(FontWeight.Medium).fontColor($r('sys.color.font_primary')).maxLines(2).textOverflow({ overflow: TextOverflow.Ellipsis }).wordBreak(WordBreak.BREAK_ALL)
          if (this.note) { Text(this.note).fontSize(12).fontColor($r('sys.color.font_secondary')).maxLines(4).textOverflow({ overflow: TextOverflow.Ellipsis }) }
        }.alignItems(HorizontalAlign.Start).layoutWeight(1)
        if (this.mark) { Text(this.mark).fontSize(11).fontWeight(FontWeight.Medium).fontColor($r('app.color.accent')).padding({ left: 8, right: 8, top: 3, bottom: 3 }).borderRadius(10).backgroundColor($r('app.color.tint')) }
        if (this.more) { SymbolGlyph($r('sys.symbol.chevron_right')).fontSize(18).fontColor([$r('sys.color.icon_tertiary')]) }
      }.width('100%').constraintSize({ minHeight: 50 }).padding({ left: 16, right: 16, top: 6, bottom: 6 })
      if (!this.last) { Divider().color($r('app.color.line')).margin({ left: 62, right: 16 }) }
    }.width('100%').stateStyles({ pressed: { .backgroundColor($r('app.color.line')) }, normal: { .backgroundColor(Color.Transparent) } })
      .onClick(() => { if (this.tap) { this.tap(); } }).gesture(LongPressGesture().onAction(() => { if (this.hold) { this.hold(); } })).accessibilityRole(this.tap ? AccessibilityRoleType.BUTTON : AccessibilityRoleType.ROLE_NONE)
  }
}

/** A round button of glass. */
@Component export struct Round {
  @Prop symbol: Resource = $r('sys.symbol.plus'); say: ResourceStr = ''; @Prop on: boolean = true; tap: () => void = () => { };
  build() {
    Button({ type: ButtonType.Circle, stateEffect: true }) { SymbolGlyph(this.symbol).fontSize(22).fontColor([this.on ? $r('sys.color.icon_primary') : $r('sys.color.icon_tertiary')]) }.width(44).height(44)
      .pane().accessibilityText(this.say as string).onClick(() => { if (this.on) { this.tap(); } })
  }
}
/** A wide one. `strong`: the one that does what the page is for. */
@Component export struct Wide {
  @Prop text: ResourceStr = ''; @Prop symbol: Resource | undefined = undefined; @Prop strong: boolean = false; @Prop on: boolean = true; @Prop bad: boolean = false; @Prop full: boolean = false; tap: () => void = () => { };
  build() {
    Button({ type: ButtonType.Capsule, stateEffect: true }) { Row({ space: 8 }) { if (this.symbol) { SymbolGlyph(this.symbol).fontSize(20).fontColor([this.ink()]) } Text(this.text).fontSize(16).fontWeight(FontWeight.Medium).fontColor(this.ink()).maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis }) }.padding({ left: 16, right: 16 }) }
      .height(48).width(this.full ? '100%' : 'auto').opacity(this.on ? 1 : .5).backgroundColor(this.strong ? $r('app.color.accent') : $r('app.color.card')).systemMaterial(glass(uiMaterial.ImmersiveStyle.REGULAR, true, this.strong ? $r('app.color.accent') : undefined)).onClick(() => { if (this.on) { this.tap(); } })
  }
  ink(): ResourceColor { return this.strong ? $r('app.color.on_accent') : this.bad ? $r('app.color.warn') : $r('sys.color.font_primary'); }
}
@Component export struct Head {
  @Prop title: ResourceStr = ''; @Prop note: ResourceStr = '';
  build() { Column({ space: 2 }) { Text(this.title).fontSize(30).fontWeight(FontWeight.Bold).fontColor($r('sys.color.font_primary')); if (this.note) { Text(this.note).fontSize(14).fontColor($r('sys.color.font_secondary')) } }.alignItems(HorizontalAlign.Start).width('100%').padding({ left: 8, right: 8, top: 12, bottom: 4 }) }
}
export function tab(of: Resource, on: Resource, name: Resource): BottomTabBarStyle { return new BottomTabBarStyle({ normal: new SymbolGlyphModifier(of), selected: new SymbolGlyphModifier(on) }, name); }
/** What the back gesture does first, the last one first. False: nothing to do. */
export class Back { private static all: (() => boolean)[] = []; /** Gives what takes it away again. */ static add(f: () => boolean): () => void { Back.all.push(f); return () => { Back.all = Back.all.filter((x) => x !== f); }; } static go(): boolean { for (let i = Back.all.length - 1; i >= 0; i--) { if (Back.all[i]()) { return true; } } return false; } }

/** One thing that can be done: an entry of a menu. */
export class Act { symbol: Resource | undefined; name: ResourceStr; act: () => void; bad: boolean = false; on: boolean = false; below: Act[] = []; constructor(symbol: Resource | undefined, name: ResourceStr, act: () => void) { this.symbol = symbol; this.name = name; this.act = act; } warn(): Act { this.bad = true; return this; } pick(on: boolean): Act { this.on = on; return this; } with(l: Act[]): Act { this.below = l; return this; } }
/** The entries of a menu in their groups. */
export class Acts { all: Act[][]; constructor(all: Act[][]) { this.all = all; } }
@Builder function below(l: Act[]) { Menu() { ForEach(l, (a: Act) => { MenuItem({ symbolEndIcon: a.symbol ? new SymbolGlyphModifier(a.symbol) : undefined, content: a.name }).selectIcon(a.on).selected(a.on).onClick(() => a.act()) }) } }
@Builder export function menuOf(m: Acts) {
  Menu() { ForEach(m.all, (g: Act[]) => { MenuItemGroup() { ForEach(g, (a: Act) => {
    if (a.below.length > 0) { MenuItem({ symbolEndIcon: a.symbol ? new SymbolGlyphModifier(a.symbol) : undefined, content: a.name, builder: () => { below(a.below) } }) }
    else { MenuItem({ symbolEndIcon: a.symbol ? new SymbolGlyphModifier(a.symbol) : undefined, content: a.name }).selectIcon(a.on).selected(a.on).contentFontColor(a.bad ? $r('app.color.warn') : $r('sys.color.font_primary')).onClick(() => a.act()) }
  }) } }) }
}
/** A button of the title bar. */
export function button(symbol: Resource, name: ResourceStr, act: () => void, id: string = '', on: boolean = true): HdsNavigationMenuItemOptions { return { content: { icon: new SymbolGlyphModifier(symbol), label: name, action: act, componentId: id, isEnabled: on } }; }
/** The same with words instead of a picture. */
export function word(name: ResourceStr, act: () => void): HdsNavigationMenuItemOptions { return { content: { label: name, action: act, type: TextStyleMode.NORMAL } }; }
/** Glass over a page: HarmonyOS draws its own material only in its bars, menus and sheets. */
@Styles function pane() { .backgroundColor(Color.Transparent).backgroundEffect({ radius: 16, saturation: 1.3, color: $r('app.color.glass') }).border({ width: 1, color: $r('app.color.rim') }).shadow({ radius: 20, color: '#1A000000', offsetY: 4 }) }
