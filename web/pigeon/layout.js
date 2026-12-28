// SPDX-License-Identifier: GPL-3.0-only
// Arrange existing controls without replacing their handlers or state.
export function arrangeWorkspace(onPage) {
  const $ = id => document.getElementById(id);
  const group = (title, nodes, extra = '') => {
    const box = document.createElement('div'); box.className = `control-group ${extra}`;
    const label = document.createElement('span'); label.className = 'control-group-label'; label.textContent = title;
    const row = document.createElement('div'); row.className = 'control-row';
    box.append(label, row); nodes.filter(Boolean).forEach(n => row.append(n)); return box;
  };
  const fold = (title, nodes) => {
    const box = document.createElement('details'); box.className = 'workspace-drawer';
    const summary = document.createElement('summary'); summary.textContent = title; box.append(summary);
    nodes.filter(Boolean).forEach(n => box.append(n)); return box;
  };
  const secondary = nodes => nodes.filter(Boolean).forEach(n => n.classList.add('secondary'));
  const main = document.querySelector('main'), sectionOf = id => $(id).closest('section');
  const note = text => { const p = document.createElement('p'); p.textContent = text; return p; };
  // Picked up before anything moves: a node outside the document has no id to find it by.
  const songs = $('songs'), device = document.querySelector('.device'), storage = document.querySelector('.storage'),
    statusBox = document.querySelector('.status-box'), help = main.querySelector(':scope > details'),
    connect = $('connect'), save = $('save'), upload = $('upload'), sendReview = $('send-review'), sendHelp = $('send-help'), cancel = $('send-cancel'),
    open = $('open').closest('label'), emulator = $('open-emulator'), undo = $('undo'), redo = $('redo'),
    read = $('read'), backup = $('backup'), restore = $('restore'), recovery = $('recovery');
  for(let i=0;i<2;i++) {
    const song = $('wave'+i).closest('article');
    const actions = song.querySelector('.timeline-actions');
    const sourceButtons = [$(`draft-stored${i}`), $(`draft-clear${i}`)];
    $(`draft-undo${i}`).textContent='Undo'; $(`draft-redo${i}`).textContent='Redo'; $(`draft-paste${i}`).textContent='Paste';
    const edit = group('Selection', ['delete','keep','split'].map(n=>$(`draft-${n}${i}`)));
    const clipboard = group('Clipboard', ['cut','copy','paste'].map(n=>$(`draft-${n}${i}`)));
    const undo = group('History', ['undo','redo'].map(n=>$(`draft-${n}${i}`)));
    actions.replaceChildren(edit, clipboard, undo); secondary([...actions.querySelectorAll('button')]);
    const fileLabel = $('file'+i).closest('label'); fileLabel.classList.add('button','secondary','add-audio'); fileLabel.firstChild.textContent='＋ Add audio files';
    const fileHint=document.createElement('p');fileHint.className='file-hint';fileHint.textContent='Choose one or more files for this slot. Add more anytime — they append to the same song.';
    const sourceTools = group('Source', [fileLabel, ...sourceButtons]);
    secondary([...sourceTools.querySelectorAll('button')]);
    song.querySelector('.song-header').after(sourceTools);
    sourceTools.after(fileHint);
    const clipBuilder = song.querySelector('.clip-builder'); clipBuilder.open=false; clipBuilder.querySelector('summary').textContent='Clip settings · trim, gain & fades';
    const appendLabel = $('append'+i).closest('label'); appendLabel.hidden=true; // Main Add audio already appends.
    const settings = fold('Export range & quality', [song.querySelector('.trim'), $('source-name'+i)]);
    clipBuilder.before(settings);
    const playback = $('trim-zoom'+i).closest('.edit-fields'); playback.classList.add('playback-controls');
    const songActions = $('apply'+i).parentElement;
    const play = group('Listen', [$('preview'+i), $('trim-stop'+i), $('stored'+i)]);
    secondary([...play.querySelectorAll('button')]);
    const view = group('View', [ $('trim-zoom'+i).closest('label'), $('trim-cursor'+i), $('trim-loop'+i).closest('label') ]);
    playback.replaceChildren(play,view); song.querySelector('.timeline-strip').after(playback);
    songActions.classList.add('commit-actions');
    song.querySelector('.wave-help').textContent='Drag to select · Backspace deletes · S splits · Scroll to zoom · Drag clips to reorder';
  }
  const chop = $('chop-wave').closest('section'); chop.id='chop-workspace';
  const playbackFields = ['chop-playpoint','chop-reverse','chop-cents','chop-gain','chop-pan','chop-xfade','chop-choke','chop-pitch','chop-attack','chop-release','chop-mode','chop-loop'].map(n=>$(n).closest('label'));
  const playbackSettings = fold('Chop playback settings', [group('Playback',playbackFields),group('Playback tools',['chop-point-cursor','chop-point-reset','chop-normalize'].map($))]);
  const assign = fold('Copy, move & detect chops', [
    group('Detect',[$('chop-sensitivity').closest('label'),$('chop-auto')]),
    group('Assign keys',[$('chop-copy').closest('label'),...['chop-paste','chop-full','chop-swap','chop-move'].map($)])
  ]);
  const chopActions = $('chop-apply').parentElement;
  chopActions.replaceChildren(group('Edit', ['chop-duplicate','chop-split','chop-merge','chop-reset'].map($)),group('History', ['chop-undo','chop-redo'].map($)),group('Listen', [...['chop-play','chop-stop'].map($),$('chop-audition').closest('label')]), $('chop-apply'));
  secondary([...chopActions.querySelectorAll('button')].filter(n=>n.id!=='chop-apply'));
  chopActions.after(playbackSettings,assign);
  secondary([$('load-chops')]);
  chop.querySelector('.section-heading').nextElementSibling.textContent='Choose a song. Select a chop to adjust its range, then apply. Scroll to zoom; drag the overview to pan.';
  const rename=$('rename-song').closest('.edit-fields');
  chop.append(fold('Song label',[rename]));
  const drums = sectionOf('pads'); drums.id='drum-workspace';
  secondary([...$('drum-settings-host').querySelectorAll('button')].filter(n=>n.id!=='pad-settings-apply'));
  const patterns=sectionOf('pattern-grid');patterns.id='pattern-workspace';
  secondary([...patterns.querySelectorAll('button')].filter(n=>['pattern-apply','session-save'].includes(n.id)===false));
  const library = sectionOf('library-name'), collection = $('chop-collection');
  secondary([...library.querySelectorAll('button')].filter(n=>n.id!=='library-save'));
  const firmware = sectionOf('firmware-file');

  // The FM1 page: ports and whole-device work. Everyday connecting and sending is in the bar.
  const fm1 = document.createElement('section'); fm1.className='kit'; fm1.id='device-tools';
  const title = document.createElement('h2'); title.textContent='FM1';
  const deviceActions = group('Whole device', [backup, restore, read, recovery]); secondary([backup, restore, read, recovery]);
  fm1.append(title, note('Press Connect FM1 below. Change the ports only if the wrong device is picked.'), device, deviceActions,
    note('A full backup holds the samples, patterns and settings. Restoring one replaces everything on the FM1; a recovery copy is saved first.'));

  const helpPage = document.createElement('section'); helpPage.className='kit';
  const helpTitle = document.createElement('h2'); helpTitle.textContent='Help'; help.querySelector('summary').remove();
  helpPage.append(helpTitle, note('1. Add audio in Songs and press Apply. 2. Cut it up in Chops, and add hits in Drums. 3. Press Connect FM1, then Send to FM1.'),
    note('A bank (.kob) holds samples and chops. A session (.pigeon) also holds the current sequence, patterns A to D and settings.'),
    note('Undo is Ctrl or Cmd+Z, redo is Shift with it. Undo changes your work here, never what is already on the FM1.'), ...help.childNodes);

  // One line on top: file, history and space. One page per task. Everything keeps its handlers.
  const top = document.createElement('section'); top.className='workspace-top';
  const heading = document.querySelector('.intro h1'), eyebrow = document.querySelector('.intro .eyebrow');
  const name = document.createElement('div'); name.append(eyebrow, heading);
  const files = document.createElement('div'); files.className='control-row'; files.append(open, emulator, undo, redo); secondary([emulator, undo, redo]);
  storage.querySelector('p').remove(); top.append(name, files, storage);

  const pages = [['songs','Songs',[songs]],['chops','Chops',[chop]],['drums','Drums',[drums]],['patterns','Patterns',[patterns]],
    ['library','Library',[library,collection]],['fm1','FM1',[fm1,firmware]],['help','Help',[helpPage]]];
  const list = document.createElement('div'); list.className='workspace-tabs'; list.setAttribute('role','tablist'); list.setAttribute('aria-label','Sample workspace');
  const panels = pages.map(([id,,nodes]) => { const panel=document.createElement('div'); panel.id='page-'+id; panel.className='workspace-page';
    panel.setAttribute('role','tabpanel'); panel.setAttribute('aria-labelledby','tab-'+id); panel.append(...nodes); return panel; });
  const tabs = pages.map(([id,label],n) => { const tab=document.createElement('button'); tab.type='button'; tab.id='tab-'+id; tab.textContent=label;
    tab.setAttribute('role','tab'); tab.setAttribute('aria-controls','page-'+id); tab.dataset.always=''; tab.onclick=()=>show(n);
    tab.onkeydown=e=>{ const to={ArrowRight:n+1,ArrowLeft:n-1,Home:0,End:pages.length-1}[e.key]; if(to===undefined)return;
      e.preventDefault(); const at=(to+pages.length)%pages.length; show(at); tabs[at].focus(); }; return tab; });
  let shown = -1;
  function show(n) {
    if(n===shown)return;
    const first = shown<0; shown=n;
    tabs.forEach((tab,i)=>{ tab.setAttribute('aria-selected',i===n); tab.tabIndex=i===n?0:-1; panels[i].hidden=i!==n; });
    if(first)return;
    tabs[n].scrollIntoView({block:'nearest',inline:'nearest'});
    if(list.getBoundingClientRect().top<=0) top.scrollIntoView({block:'start'});   // a new page starts at its beginning
    onPage?.(pages[n][0]);
  }
  list.append(...tabs);

  // Connect, save and send stay in reach on every page, with the review, the messages and the progress beside them.
  const bar = document.createElement('section'); bar.className='action-bar'; bar.setAttribute('aria-label','Connect, save and send');
  const actions = document.createElement('div'); actions.className='action-buttons';
  upload.textContent='Send to FM1'; actions.append(connect, save, upload); secondary([connect, save, cancel]);
  statusBox.append(sendHelp); bar.append(sendReview, statusBox, actions);
  main.replaceChildren(top, list, ...panels, bar);
  show(0);
}
