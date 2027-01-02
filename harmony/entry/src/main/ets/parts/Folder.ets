import { CustomContentDialog, SymbolGlyphModifier, uiMaterial } from '@kit.ArkUI';
import { deviceInfo, pasteboard } from '@kit.BasicServicesKit';
import { KeyCode } from '@kit.InputKit';
import { BottomBuilderParams, HdsNavDestination, HdsNavDestinationAttribute, HdsNavigationTitleBarOptions, hdsMaterial, ScrollEffectType, TitleBarStyleOptions } from '@kit.UIDesignKit';
import { About, App, Changes, Door, Entry, Listing, Made, Question, size, Step, why } from './Door';
import { Act, Acts, button, Empty, glass, menuOf, Round, Tool, under, Wide, word } from './Glass';
import { Details } from './Details';
import { Install } from './Installing';
import { above, At, Clip, day, end, join, Known, leaf, look, PACKAGES, Pages, Rows, Shown } from './Kinds';

/** One folder: a page of its own, so that HarmonyOS goes to and fro between folders as between all other pages. */
@Component export struct Folder {
  at: At = new At(''); @StorageProp('top') top: number = 0; @StorageProp('wide') wide: number = 0; @StorageLink('here') spot: string = '-'; @State about: Entry | null = null; @State details: boolean = false;
  @State files: Entry[] = []; private rows: Rows<Entry> = new Rows<Entry>([]); @State count: number = 0; @State wrong: ResourceStr = ''; @State busy: boolean = true;
  @StorageLink('touched') touched: number = 0; @StorageProp('known') @Watch('again') known: number = 0; @StorageLink('marks') marks: string[] = []; @StorageLink('order') @Watch('sorted') order: string = 'name'; @StorageLink('down') @Watch('sorted') down: boolean = false; @StorageLink('hidden') @Watch('sorted') hidden: boolean = true; @StorageLink('held') held: Clip | null = null;
  @State finding: boolean = false; @State find: string = ''; @State found: boolean = false; @State picking: boolean = false; @State picked: string[] = []; @State step: Step | null = null; private halt: boolean = false;
  private chosen: Entry | null = null; private naming: string = ''; @State word: string = ''; private asking: boolean = false; private typing: boolean = false; private seen: number = -1; private turn: number = 0;
  private pc: boolean = deviceInfo.deviceType === '2in1'; private last: string = ''; private then: number = 0; private scroll: ListScroller = new ListScroller();
  private dialog: CustomDialogController | null = null;

  sorted(): void { this.show(); }
  /** The names of the apps have come. */
  again(): void { if (this.files.length > 0) { this.show(); } }
  say(t: ResourceStr): void { this.getUIContext().getPromptAction().showToast({ message: t, duration: 2500 }); }
  fail(e: Error): void { this.say(why(e)); }
  /** A folder is a page; one that lies below already is gone back to. */
  go(p: string): void {
    for (let i = Pages.stack.size() - 1; i >= 0; i--) { const a = Pages.stack.getParamByIndex(i) as At; if (a instanceof At && !a.changes && a.path === p) { Pages.stack.popToIndex(i); return; } } Pages.folder(p);
  }
  unfind(): void { const was = this.found; this.finding = false; this.found = false; this.find = ''; if (was) { this.load(); } else { this.show(); } }
  unpick(): void { this.picking = false; this.picked = []; }
  here(): boolean { return !this.at.changes && !this.found; }

  show(): void {
    const w = this.find.trim().toLowerCase(); const l = this.files.filter((x: Entry) => (this.hidden || this.at.changes || !x.name.startsWith('.')) && (this.found || !w || x.name.toLowerCase().includes(w) || (Known.of(x.name)?.name.toLowerCase().includes(w) ?? false)));
    const s = this.down ? -1 : 1; const names = (a: Entry, b: Entry): number => a.name.localeCompare(b.name);
    l.sort((a: Entry, b: Entry) => a.folder !== b.folder ? (a.folder ? -1 : 1) : s * (this.order === 'size' ? a.size - b.size || names(a, b) : this.order === 'time' ? a.time - b.time || names(a, b) : this.order === 'kind' ? end(a.name).localeCompare(end(b.name)) || names(a, b) : names(a, b)));
    this.rows.put(l); this.count = l.length;
  }
  async load(): Promise<void> {
    const t = ++this.turn; this.busy = true; this.wrong = ''; this.seen = this.touched;
    try {
      if (this.at.changes) { const c = await Door.ask<Changes>({ do: 'changes' }); if (t !== this.turn) { return; } this.files = c.files.map((p: string): Entry => { return { name: leaf(p), path: p, folder: false, size: 0, time: 0, link: '', changed: true, mode: 0 }; }); }
      else { const l = await Door.ask<Listing>({ do: 'list', path: this.at.path }); if (t !== this.turn) { return; } this.files = l.files; }
      this.show();
    } catch (e) { if (t === this.turn) { this.files = []; this.count = 0; this.wrong = why(e as Error); } } finally { if (t === this.turn) { this.busy = false; } }
  }

  /** Looks for a name in this folder and everything below. */
  async deeper(): Promise<void> { const w = this.find.trim(); if (!w) { return; } this.getUIContext().getFocusController().clearFocus(); const l = await this.run<Listing>({ do: '', what: 'find', path: this.at.path, word: w }); if (l) { this.turn++; this.found = true; this.files = l.files; this.wrong = ''; this.show(); } }
  /** Work that takes its time, with how far it is on the screen. */
  async run<T>(q: Question): Promise<T | null> {
    if (this.step) { return null; } this.halt = false; this.step = { at: 0, of: 0, name: '', error: '', done: false, result: {} };
    try { return await Door.task<T>(q, (s: Step) => { this.step = s; return !this.halt; }); } catch (e) { this.fail(e as Error); return null; } finally { this.step = null; }
  }
  after(t?: ResourceStr): void { this.touched++; if (t) { this.say(t); } if (this.found) { this.deeper(); } else { this.load(); } }
  async finish(q: Question): Promise<void> { const r = await this.run<Object>(q); if (r) { this.unpick(); this.after($r('app.string.done')); } else { this.load(); } }
  /** With the mouse of a PC a click marks, a second one opens; Ctrl adds to what is marked, Shift reaches to it. A finger opens at once. */
  click(e: ClickEvent, f: Entry): void {
    if (!this.pc || e.source !== SourceType.Mouse || this.picking) { if (!this.picking) { this.picked = []; } this.tap(f); return; } const again = this.last === f.path && Date.now() - this.then < 450; const keys = (k: string): boolean => e.getModifierKeyState ? e.getModifierKeyState([k]) : false;
    if (keys('Ctrl')) { this.picked = this.picked.includes(f.path) ? this.picked.filter((x: string) => x !== f.path) : this.picked.concat([f.path]); this.last = f.path; this.then = 0; return; }
    if (keys('Shift') && this.last) { const l = this.rowsPaths(); const a = l.indexOf(this.last); const b = l.indexOf(f.path); if (a >= 0 && b >= 0) { this.picked = l.slice(Math.min(a, b), Math.max(a, b) + 1); return; } }
    this.picked = [f.path]; this.last = f.path; this.then = Date.now(); if (again) { this.then = 0; this.tap(f); }
  }
  marked(): Entry | undefined { return this.picked.length === 1 ? this.files.find((x: Entry) => x.path === this.picked[0]) : undefined; }
  press(e: KeyEvent): boolean {
    if (e.type !== KeyType.Down || this.typing || this.asking) { return false; } const ctrl = e.getModifierKeyState ? e.getModifierKeyState(['Ctrl']) : false; const one = this.marked(); const here = this.here();
    if (ctrl) { switch (e.keyCode) { case KeyCode.KEYCODE_C: this.take(this.picked, false); return true; case KeyCode.KEYCODE_X: this.take(this.picked, true); return true; case KeyCode.KEYCODE_V: if (here) { this.paste(); } return true; case KeyCode.KEYCODE_A: this.picked = this.rowsPaths(); return true; case KeyCode.KEYCODE_F: this.finding = true; return true; case KeyCode.KEYCODE_L: this.ask('path', '/' + this.at.path); return true; default: return false; } }
    switch (e.keyCode) {
      case KeyCode.KEYCODE_FORWARD_DEL: this.remove(this.picked); return true; case KeyCode.KEYCODE_F2: if (one) { this.chosen = one; this.ask('name', one.name); } return true; case KeyCode.KEYCODE_F5: this.load(); return true;
      case KeyCode.KEYCODE_ENTER: case KeyCode.KEYCODE_NUMPAD_ENTER: if (one) { this.tap(one); } return true; case KeyCode.KEYCODE_DEL: if (this.here() && this.at.path) { this.go(above(this.at.path)); } return true; case KeyCode.KEYCODE_SPACE: if (one) { this.info(one); } return true;
      case KeyCode.KEYCODE_DPAD_DOWN: case KeyCode.KEYCODE_DPAD_UP: { const l = this.rowsPaths(); if (l.length === 0) { return true; } const n = l.indexOf(this.last); const to = Math.max(0, Math.min(l.length - 1, n < 0 ? 0 : n + (e.keyCode === KeyCode.KEYCODE_DPAD_DOWN ? 1 : -1))); this.last = l[to]; this.picked = [l[to]]; this.scroll.scrollToIndex(to, false, ScrollAlign.AUTO); return true; }
      default: return false;
    }
  }
  tap(f: Entry): void { if (this.picking) { this.picked = this.picked.includes(f.path) ? this.picked.filter((x: string) => x !== f.path) : this.picked.concat([f.path]); return; } if (f.folder) { this.go(f.path); return; } this.view(f); }
  async view(f: Entry): Promise<void> {
    this.getUIContext().getFocusController().clearFocus();
    if (PACKAGES.includes(end(f.name))) { this.install(f); return; }
    try { const a = await Door.ask<About>({ do: 'about', path: f.path }); if (a.kind === 'zip' || a.kind === 'tar') { this.unpack(f); return; } this.as(a, a.kind === 'text' ? (a.size > 1048576 ? 'hex' : 'text') : a.kind === 'image' || a.kind === 'table' ? a.kind : 'hex'); } catch (e) { if (this.at.changes) { this.info(f); } else { this.fail(e as Error); } }
  }
  as(f: Entry, how: string): void { Pages.stack.pushPathByName('file', new Shown(f, how)); }
  info(f: Entry): void { this.about = f; this.details = true; }
  @Builder facts() { if (this.about) { Details({ file: this.about, changed: () => { this.after(); }, restore: () => { this.details = false; if (this.about) { this.restore(this.about); } } }) } }
  async install(f: Entry): Promise<void> { const n = Door.fresh('-' + f.name); try { await Door.ask<Object>({ do: 'read', path: f.path, as: n }, 180); Install.take([n]); } catch (e) { this.fail(e as Error); } }
  unpack(f: Entry): void { this.sure(f.name, $r('app.string.unpack_ask'), $r('app.string.unpack'), async () => { const m = await this.run<Made>({ do: '', what: 'unpack', path: f.path, to: above(f.path) }); if (m) { this.after(); this.go(m.path); } }, false); }
  sure(title: string, text: ResourceStr, go: ResourceStr, then: () => void, bad: boolean = true): void { this.getUIContext().showAlertDialog({ title: title, message: text, autoCancel: true, systemMaterial: glass(), primaryButton: { value: $r('app.string.cancel'), action: () => { } }, secondaryButton: { value: go, fontColor: bad ? $r('app.color.warn') : $r('app.color.accent'), action: () => then() } }); }
  remove(l: string[]): void { if (l.length === 0) { return; } this.sure(l.length === 1 ? leaf(l[0]) : `${l.length}`, l.every((p: string) => p.startsWith('data/')) ? $r('app.string.delete_ask_data') : $r('app.string.delete_ask'), $r('app.string.delete'), () => { this.finish({ do: '', what: 'delete', files: l }); }); }
  take(l: string[], cut: boolean): void { if (l.length > 0) { this.held = new Clip(l, cut); this.unpick(); } }
  paste(): void {
    const c = this.held; if (!c) { return; } const put = (clash: string): void => { this.run<Object>({ do: '', what: c.cut ? 'move' : 'copy', files: c.files, to: this.at.path, clash: clash }).then((r) => { if (r) { if (c.cut) { this.held = null; } this.after($r('app.string.done')); } else { this.load(); } }); };
    const twice = c.files.filter((p: string) => above(p) !== this.at.path && this.files.some((x: Entry) => x.name === leaf(p))); if (twice.length === 0) { put('both'); return; }
    this.getUIContext().showAlertDialog({ title: twice.length === 1 ? leaf(twice[0]) : `${twice.length}`, message: $r('app.string.clash'), autoCancel: true, systemMaterial: glass(), buttonDirection: DialogButtonDirection.VERTICAL, buttons: [{ value: $r('app.string.keep_both'), action: () => put('both') }, { value: $r('app.string.overwrite'), fontColor: $r('app.color.warn'), action: () => put('replace') }, { value: $r('app.string.skip'), action: () => put('skip') }, { value: $r('app.string.cancel'), action: () => { } }] });
  }
  star(p: string): void { this.marks = this.marks.includes(p) ? this.marks.filter((x: string) => x !== p) : this.marks.concat([p]); }
  async keepCopy(f: Entry): Promise<void> { const n = Door.fresh('-keep'); try { await Door.ask<Object>({ do: 'read', path: f.path, as: n }, 180); if (await Door.keep(n, f.name)) { this.say($r('app.string.saved')); } } catch (e) { this.fail(e as Error); } finally { Door.drop(n); } }
  async replace(f: Entry): Promise<void> { try { const n = await Door.choose(1); if (n.length > 0) { await Door.ask<Object>({ do: 'write', path: f.path, from: n[0] }, 180); this.after($r('app.string.saved')); } } catch (e) { this.fail(e as Error); } }
  async add(): Promise<void> { try { const l = await Door.choose(50); for (const n of l) { await Door.ask<Object>({ do: 'write', path: join(this.at.path, Door.shown(n)), from: n }, 180); } if (l.length > 0) { this.after($r('app.string.done')); } } catch (e) { this.fail(e as Error); this.load(); } }
  restore(f: Entry): void { Door.ask<Object>({ do: 'restore', path: f.path }).then(() => { this.after($r('app.string.restored')); }).catch((e: Error) => { this.fail(e); }); }

  title(): Resource { switch (this.naming) { case 'folder': return $r('app.string.new_folder'); case 'file': return $r('app.string.new_file'); case 'link': return $r('app.string.new_link'); case 'path': return $r('app.string.go_to'); case 'pack': return $r('app.string.pack'); default: return $r('app.string.rename'); } }
  ask(what: string, first: string): void {
    this.naming = what; this.word = first; this.asking = true;
    this.dialog = new CustomDialogController({ builder: CustomContentDialog({ primaryTitle: this.title(), contentBuilder: () => { this.field() }, buttons: [{ value: $r('app.string.cancel'), action: () => { } }, { value: $r('app.string.done'), action: () => { this.named(); } }] }), autoCancel: true, onWillDisappear: () => { this.asking = false; } }); this.dialog.open();
  }
  @Builder field() { Column({ space: 8 }) { if (this.naming === 'link') { Text($r('app.string.link_note')).fontSize(13).fontColor($r('sys.color.font_secondary')).width('100%') } TextInput({ text: $$this.word, placeholder: this.naming === 'path' || this.naming === 'link' ? '/' : $r('app.string.name') }).height(48).defaultFocus(true).type(InputType.URL).onSubmit(() => { this.dialog?.close(); this.named(); }) } }
  async named(): Promise<void> {
    const w = this.word.trim(); if (!w) { return; } const f = this.chosen;
    try {
      if (this.naming === 'path') { const p = w.replace(/^\/+|\/+$/g, ''); if (p) { const a = await Door.ask<About>({ do: 'about', path: p }); if (a.folder) { this.go(p); } else { this.view(a); } } else { this.go(''); } return; }
      if (this.naming === 'link') { await Door.ask<Object>({ do: 'link', path: join(this.at.path, leaf(w)), to: w }); this.after($r('app.string.done')); return; }
      if (w.includes('/')) { this.say($r('app.string.e_name')); return; }
      if (this.naming === 'pack') { await this.finish({ do: '', what: 'pack', files: this.picked.length > 0 ? this.picked : f ? [f.path] : [], to: join(this.at.path, w.toLowerCase().endsWith('.zip') ? w : w + '.zip') }); return; }
      if (this.naming === 'folder') { await Door.ask<Object>({ do: 'folder', path: join(this.at.path, w) }); }
      else if (this.naming === 'file') { if (this.files.some((x: Entry) => x.name === w)) { this.say($r('app.string.clash')); return; } await Door.ask<Object>({ do: 'write', path: join(this.at.path, w), from: Door.put('') }); }
      else if (f && w !== f.name) { await Door.ask<Object>({ do: 'move', path: f.path, to: join(above(f.path), w) }); }
      this.after($r('app.string.done'));
    } catch (e) { this.fail(e as Error); }
  }

  fresh(): Act[] { return [new Act($r('sys.symbol.folder_badge_plus'), $r('app.string.new_folder'), () => this.ask('folder', '')), new Act($r('sys.symbol.square_and_pencil'), $r('app.string.new_file'), () => this.ask('file', '')), new Act($r('sys.symbol.link'), $r('app.string.new_link'), () => this.ask('link', '/')), new Act($r('sys.symbol.square_and_arrow_down'), $r('app.string.add_file'), () => { this.add(); })]; }
  kinds(): Resource { return this.order === 'size' ? $r('app.string.size') : this.order === 'time' ? $r('app.string.time') : this.order === 'kind' ? $r('app.string.kind') : $r('app.string.name'); }
  by(k: string, n: Resource): Act { return new Act(this.order !== k ? undefined : this.down ? $r('sys.symbol.chevron_down') : $r('sys.symbol.chevron_up'), n, () => { if (this.order === k) { this.down = !this.down; } else { this.order = k; } }).pick(this.order === k); }
  ways(): Act[] { return [this.by('name', $r('app.string.name')), this.by('kind', $r('app.string.kind')), this.by('time', $r('app.string.time')), this.by('size', $r('app.string.size'))]; }
  more(): Act[][] {
    const p = this.at.path; const one: Act[] = []; if (!this.at.changes) { const on = this.marks.includes(p); one.push(new Act(on ? $r('sys.symbol.star_fill') : $r('sys.symbol.star'), on ? $r('app.string.unmark') : $r('app.string.mark'), () => this.star(p)), new Act($r('sys.symbol.arrow_right_folder_circle'), $r('app.string.go_to'), () => this.ask('path', '/' + p))); }
    one.push(new Act($r('sys.symbol.arrow_clockwise'), $r('app.string.refresh'), () => { this.load(); })); return [one, [new Act(this.hidden ? $r('sys.symbol.eye') : $r('sys.symbol.eye_slash'), $r('app.string.hidden'), () => { this.hidden = !this.hidden; }).pick(this.hidden)]];
  }
  can(f: Entry): Act[][] {
    const one: Act[] = []; const two: Act[] = [new Act($r('sys.symbol.plus_square_on_square'), $r('app.string.copy'), () => this.take([f.path], false)), new Act($r('sys.symbol.cut'), $r('app.string.cut'), () => this.take([f.path], true)), new Act($r('sys.symbol.rename'), $r('app.string.rename'), () => { this.chosen = f; this.ask('name', f.name); }), new Act($r('sys.symbol.rectangle_on_rectangle'), $r('app.string.copy_path'), () => { pasteboard.getSystemPasteboard().setDataSync(pasteboard.createData(pasteboard.MIMETYPE_TEXT_PLAIN, '/' + f.path)); this.say('/' + f.path); })];
    if (!this.here()) { one.push(new Act($r('sys.symbol.folder'), $r('app.string.show_place'), () => this.go(above(f.path)))); } if (!f.folder) { one.push(new Act($r('sys.symbol.doc_text'), $r('app.string.as_text'), () => this.as(f, 'text')), new Act($r('sys.symbol.code'), $r('app.string.as_hex'), () => this.as(f, 'hex'))); } one.push(new Act($r('sys.symbol.info_circle'), $r('app.string.about'), () => this.info(f)));
    const three: Act[] = [new Act($r('sys.symbol.doc_zipper'), $r('app.string.pack'), () => { this.chosen = f; this.picked = []; this.ask('pack', f.name + '.zip'); })];
    if (['zip', 'tar', 'gz', 'tgz', 'jar', 'apk'].concat(PACKAGES).includes(end(f.name))) { three.push(new Act($r('sys.symbol.archivebox'), $r('app.string.unpack'), () => this.unpack(f))); }
    if (f.folder) { const on = this.marks.includes(f.path); three.push(new Act(on ? $r('sys.symbol.star_fill') : $r('sys.symbol.star'), on ? $r('app.string.unmark') : $r('app.string.mark'), () => this.star(f.path))); } else { three.push(new Act($r('sys.symbol.arrow_up_to_line'), $r('app.string.replace'), () => { this.replace(f); }), new Act($r('sys.symbol.square_and_arrow_down'), $r('app.string.export'), () => { this.keepCopy(f); })); }
    if (f.changed) { three.push(new Act($r('sys.symbol.arrow_counterclockwise'), $r('app.string.restore'), () => this.restore(f))); }
    one.push(new Act($r('sys.symbol.checkmark_circle'), $r('app.string.select'), () => { this.picking = true; this.picked = [f.path]; }));
    return [two, one, three, [new Act($r('sys.symbol.trash'), $r('app.string.delete'), () => this.remove([f.path])).warn()]];
  }

  name(f: Entry): string { return f.folder ? (Known.of(f.name)?.name ?? f.name) : f.name; }
  note(f: Entry): string { if (!this.here()) { return '/' + above(f.path); } const n = f.folder ? (this.name(f) !== f.name ? f.name : day(f.time)) : `${day(f.time)} - ${size(f.size)}`; return f.link ? `${n}  → ${f.link}` : n; }
  bar(): HdsNavigationTitleBarOptions {
    const style: TitleBarStyleOptions = { systemMaterialEffect: { materialType: hdsMaterial.MaterialType.IMMERSIVE, materialLevel: hdsMaterial.MaterialLevel.ADAPTIVE }, scrollEffectOpts: { enableScrollEffect: true, scrollEffectType: ScrollEffectType.GRADIENT_BLUR } };
    const search: BottomBuilderParams = { builder: () => { this.search() }, height: 60 }; const way: BottomBuilderParams = { builder: () => { this.way() }, height: 60 }; const below: BottomBuilderParams | undefined = this.finding ? search : this.at.changes ? undefined : way;
    if (this.picking) { let n = 0; this.files.forEach((x: Entry) => { if (this.picked.includes(x.path)) { n += x.size; } }); const all = this.picked.length === this.count; return { avoidLayoutSafeArea: true, style: style, content: { title: { mainTitle: $r('app.string.picked', this.picked.length), subTitle: size(n) }, backIcon: { icon: new SymbolGlyphModifier($r('sys.symbol.xmark')), action: () => this.unpick() }, menu: { value: [word(all ? $r('app.string.none') : $r('app.string.all'), () => { this.picked = all ? [] : this.rowsPaths(); })] }, bottomBuilder: below } }; }
    return { avoidLayoutSafeArea: true, style: style, content: { title: { mainTitle: this.at.changes ? $r('app.string.changes') : this.at.path ? (Known.of(leaf(this.at.path))?.name ?? leaf(this.at.path)) : $r('app.string.root') }, backIcon: { icon: new SymbolGlyphModifier($r('sys.symbol.chevron_left')), action: () => { Pages.stack.pop(); } }, menu: { value: [word($r('app.string.select'), () => { this.picking = true; }), button($r('sys.symbol.magnifyingglass'), $r('app.string.search'), () => { if (this.finding) { this.unfind(); } else { this.finding = true; } })] }, bottomBuilder: below } };
  }
  /** How much of the top the title bar covers; the list begins below it and passes behind it. */
  covered(): number { return this.getUIContext().px2vp(this.top) + 56 + (this.at.changes && !this.finding ? 4 : 62); }
  @Builder search() { Column() { Search({ value: this.find, placeholder: $r('app.string.search') }).width('100%').height(48).backgroundColor($r('app.color.card')).searchButton($r('app.string.below_too')).id('find').onAppear(() => { setTimeout(() => { try { this.getUIContext().getFocusController().requestFocus('find'); } catch (e) { } }, 50); }).onChange((t: string) => { if (t !== this.find) { this.find = t; if (!this.found) { this.show(); } } }).onFocus(() => { this.typing = true; }).onBlur(() => { this.typing = false; }).onSubmit(() => { this.deeper(); }) }.width('100%').height(60).padding({ left: 16, right: 16, top: 6, bottom: 6 }) }
  /** The way to this folder; each step leads back to its page. */
  @Builder way() {
    Column() { Scroll() { Row() {
      this.stop($r('app.string.root'), '')
      ForEach(this.at.path ? this.at.path.split('/') : [], (w: string, i: number) => { SymbolGlyph($r('sys.symbol.chevron_right')).fontSize(14).fontColor([$r('sys.color.icon_tertiary')]).margin({ left: 6, right: 6 }); this.stop(w, this.at.path.split('/').slice(0, i + 1).join('/')) }, (w: string, i: number) => `${i}/${w}`)
    }.height('100%').padding({ left: 18, right: 18 }) }.scrollable(ScrollDirection.Horizontal).scrollBar(BarState.Off).align(Alignment.Start).initialOffset({ xOffset: '100%' }).width('100%').height(48).borderRadius(24).clip(true).backgroundColor(under($r('app.color.card'))).systemMaterial(glass(uiMaterial.ImmersiveStyle.REGULAR)) }.width('100%').height(60).padding({ left: 16, right: 16, top: 6, bottom: 6 })
  }
  @Builder stop(t: ResourceStr, p: string) { Text(t).fontSize(16).fontColor(p === this.at.path ? $r('sys.color.font_primary') : $r('sys.color.font_secondary')).fontWeight(p === this.at.path ? FontWeight.Medium : FontWeight.Regular).onClick(() => { if (p !== this.at.path) { this.go(p); } else { this.ask('path', '/' + p); } }) }
  @Builder line(f: Entry) {
    Row({ space: 14 }) {
      Stack({ alignContent: Alignment.BottomEnd }) {
        if (f.folder && Known.of(f.name)?.icon) { Image(Door.uri(Known.of(f.name)!.icon)).width(30).height(30).borderRadius(8).draggable(false) } else { Stack() { SymbolGlyph(look(f).symbol).fontSize(f.folder ? 31 : 26).fontColor([f.folder ? $r('app.color.folder') : look(f).color]) }.width(32).height(32) }
        if (f.changed) { Circle().width(9).height(9).fill($r('app.color.accent')) }
      }.width(32).height(32)
      Column({ space: 1 }) {
        Text(this.name(f)).fontSize(15).fontWeight(FontWeight.Medium).fontColor($r('sys.color.font_primary')).maxLines(2).textOverflow({ overflow: TextOverflow.Ellipsis }).ellipsisMode(EllipsisMode.CENTER).wordBreak(WordBreak.BREAK_ALL)
        Text(this.note(f)).fontSize(12).fontColor($r('sys.color.font_secondary')).maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis })
      }.alignItems(HorizontalAlign.Start).layoutWeight(1)
      if (this.picking) { SymbolGlyph(this.picked.includes(f.path) ? $r('sys.symbol.checkmark_circle_fill') : $r('sys.symbol.circle')).fontSize(22).fontColor([this.picked.includes(f.path) ? $r('app.color.accent') : $r('sys.color.icon_tertiary')]) }
      else if (f.folder) { SymbolGlyph($r('sys.symbol.chevron_right')).fontSize(18).fontColor([$r('sys.color.icon_tertiary')]) }
    }.width('100%').constraintSize({ minHeight: 50 }).padding({ left: 20, right: 20, top: 6, bottom: 6 }).backgroundColor(!this.picking && this.picked.includes(f.path) ? $r('app.color.tint') : Color.Transparent)
  }
  @Builder newMenu() { menuOf(new Acts([this.fresh()])) }
  @Builder sortMenu() { menuOf(new Acts([this.ways()])) }
  @Builder moreMenu() { menuOf(new Acts(this.more())) }
  @Builder fileMenu(f: Entry) { menuOf(new Acts(this.can(f))) }
  @Builder ball(s: Resource) { SymbolGlyph(s).fontSize(24).fontColor([$r('sys.color.icon_primary')]) }
  /** What stands at the bottom: new, the order, the rest. While several are chosen, what can be done with them. */
  @Builder foot() {
    Column() {
      if (this.step) { Row({ space: 14 }) { LoadingProgress().width(32).height(32).color($r('app.color.accent')); Column({ space: 2 }) { Text(this.halt ? $r('app.string.stopping') : this.step.of > 1 ? `${this.step.at} / ${this.step.of}` : this.step.at > 0 ? `${this.step.at}` : $r('app.string.working')).fontSize(14).fontWeight(FontWeight.Medium); Text(this.step.name).fontSize(12).fontColor($r('sys.color.font_secondary')).maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis }) }.alignItems(HorizontalAlign.Start).layoutWeight(1); Wide({ text: $r('app.string.cancel'), on: !this.halt, tap: () => { this.halt = true; } }) }.panel(560).pane() }
      else if (this.picking || this.picked.length > 1) { Row() { Tool({ symbol: $r('sys.symbol.plus_square_on_square'), name: $r('app.string.copy'), on: this.picked.length > 0, tap: () => this.take(this.picked, false) }); Tool({ symbol: $r('sys.symbol.cut'), name: $r('app.string.cut'), on: this.picked.length > 0, tap: () => this.take(this.picked, true) }); Tool({ symbol: $r('sys.symbol.doc_zipper'), name: 'ZIP', on: this.picked.length > 0, tap: () => this.ask('pack', (this.at.path ? leaf(this.at.path) : 'root') + '.zip') }); Tool({ symbol: $r('sys.symbol.trash'), name: $r('app.string.delete'), on: this.picked.length > 0, bad: true, tap: () => this.remove(this.picked) }) }.panel(320).pane() }
      else if (this.held) { Row({ space: 10 }) { Column({ space: 2 }) { Text(this.held.files.length === 1 ? leaf(this.held.files[0]) : $r('app.string.items', this.held.files.length)).fontSize(14).fontWeight(FontWeight.Medium).maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis }); Text(this.held.cut ? $r('app.string.cut') : $r('app.string.copy')).fontSize(12).fontColor($r('sys.color.font_secondary')) }.alignItems(HorizontalAlign.Start).layoutWeight(1); Wide({ text: $r('app.string.paste'), strong: true, on: this.here(), tap: () => this.paste() }); Round({ symbol: $r('sys.symbol.xmark'), say: $r('app.string.cancel'), tap: () => { this.held = null; } }) }.panel(560).pane() }
      else { Row() {
        Button({ type: ButtonType.Circle, stateEffect: true }) { this.ball($r('sys.symbol.folder_badge_plus')) }.width(48).height(48).pane().visibility(this.here() ? Visibility.Visible : Visibility.Hidden).accessibilityText($r('app.string.create')).bindMenu(this.newMenu(), { placement: Placement.TopLeft, systemMaterial: glass(uiMaterial.ImmersiveStyle.REGULAR) })
        Button({ type: ButtonType.Capsule, stateEffect: true }) { Row({ space: 6 }) { Text(this.kinds()).fontSize(16).fontWeight(FontWeight.Medium).fontColor($r('sys.color.font_primary')); SymbolGlyph($r('sys.symbol.arrowtriangle_down_fill')).fontSize(12).fontColor([$r('sys.color.icon_primary')]) }.padding({ left: 24, right: 24 }) }.height(48).pane().accessibilityText($r('app.string.sort')).bindMenu(this.sortMenu(), { placement: Placement.Top, systemMaterial: glass(uiMaterial.ImmersiveStyle.REGULAR) })
        Button({ type: ButtonType.Circle, stateEffect: true }) { this.ball($r('sys.symbol.ellipsis_circle')) }.width(48).height(48).pane().accessibilityText($r('app.string.more')).bindMenu(this.moreMenu(), { placement: Placement.TopRight, systemMaterial: glass(uiMaterial.ImmersiveStyle.REGULAR) })
      }.width('100%').justifyContent(FlexAlign.SpaceBetween).hitTestBehavior(HitTestMode.None) }
    }.width('100%').padding({ left: 20, right: 20, bottom: 32 }).hitTestBehavior(HitTestMode.None)
  }

  build() {
    HdsNavDestination() {
      Stack({ alignContent: Alignment.Bottom }) {
        if (this.count === 0) { Column() { if (this.busy) { LoadingProgress().width(48).height(48).margin(48).color($r('app.color.accent')) } else { Empty({ symbol: this.finding || this.found ? $r('sys.symbol.magnifyingglass') : $r('sys.symbol.folder'), text: this.wrong ? this.wrong : $r('app.string.nothing') }) } }.width('100%').height('100%').padding({ top: this.covered() }) }
        else { List({ scroller: this.scroll }) {
          LazyForEach(this.rows, (f: Entry) => { ListItem() { this.line(f) }.stateStyles({ pressed: { .backgroundColor($r('app.color.line')) }, normal: { .backgroundColor(Color.Transparent) } }).hoverEffect(HoverEffect.Highlight).onClick((e: ClickEvent) => this.click(e, f)).bindContextMenu(this.fileMenu(f), ResponseType.LongPress, { preview: MenuPreviewMode.IMAGE, systemMaterial: glass(uiMaterial.ImmersiveStyle.REGULAR) }).bindContextMenu(this.fileMenu(f), ResponseType.RightClick, { systemMaterial: glass(uiMaterial.ImmersiveStyle.REGULAR) }) }, (f: Entry) => `${f.path}/${f.time}/${f.size}/${this.known}`)
        }.width('100%').height('100%').contentStartOffset(this.covered()).contentEndOffset(110).divider({ strokeWidth: 1, color: $r('app.color.line'), startMargin: 66, endMargin: 20 }).scrollBar(BarState.Auto).edgeEffect(EdgeEffect.Spring, { alwaysEnabled: true }).cachedCount(8) }
        this.foot()
      }.width('100%').height('100%').focusable(true).defaultFocus(true).onKeyEvent((e: KeyEvent) => this.press(e)).bindSheet($$this.details, this.facts(), { height: SheetSize.FIT_CONTENT, showClose: false, dragBar: true, enableOutsideInteractive: false, backgroundColor: $r('app.color.ground') })
    }.titleBar(this.bar()).bindToScrollable([this.scroll]).backgroundColor($r('app.color.ground'))
      .onShown(() => { this.spot = this.at.changes ? '*' : this.at.path; if (this.seen !== this.touched) { this.load(); } }).onBackPressed(() => { if (this.picking) { this.unpick(); return true; } if (this.finding || this.found) { this.unfind(); return true; } return false; })
  }
  rowsPaths(): string[] { const l: string[] = []; for (let i = 0; i < this.rows.totalCount(); i++) { l.push(this.rows.getData(i).path); } return l; }
}
/** Glass over a page: HarmonyOS draws its own material only in its bars, menus and sheets. */
@Styles function pane() { .backgroundColor(Color.Transparent).backgroundEffect({ radius: 16, saturation: 1.3, color: $r('app.color.glass') }).border({ width: 1, color: $r('app.color.rim') }).shadow({ radius: 20, color: '#1A000000', offsetY: 4 }) }
@Extend(Row) function panel(w: number) { .width('100%').constraintSize({ minHeight: 64, maxWidth: w }).padding({ left: 16, right: 12, top: 6, bottom: 6 }).borderRadius(32) }
