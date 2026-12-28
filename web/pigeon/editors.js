// SPDX-License-Identifier: GPL-3.0-only
import {
  inspect,
  component,
  encodedPad,
  replaceKit,
  crc,
  normalize,
} from "./bank.js";
import {
  songChops,
  originalSongChops,
  saveChops,
  padSettings,
  savePadSettings,
  renameSong,
  scanChops,
  project,
  readStep,
  editStep,
  patternLength,
  updateObject,
} from "./editing.js";
import { unb64 } from "./device.js";
import {normalizedGain,chopPreview} from "./chop-audio.js";
import { WaveEditor } from "./wave-editor-v2.js";
export function editors(api) {
  const $ = (id) => document.getElementById(id);
  let auditionTimer;
  let loaded = null,
    slot = 1,
    chop = 0,
    chops = [],
    pcm = null,
    pad = 0,
    object = 0,
    track = 0,
    step = 0;
  const block = document.createElement("section");
  block.className = "kit";
  block.innerHTML = `<div class="section-heading"><h2>Chop editor</h2><label>Song<select id="chop-song"><option value="1">Song 1</option><option value="2">Song 2</option></select></label><button id="load-chops" data-bank>Load waveform</button></div><p>Drag the S/E flags to trim, or drag the selected region to move it. Click to place the cursor. Shift-drag makes a new selection. Scroll to zoom; drag the overview to pan. Double-click resets the view. Edits remain local until you send the bank. To overwrite a key, select its destination chop, choose Copy from, then Copy whole chop here. Swap exchanges both keys. Move shifts the intervening keys without discarding chops. Copy replaces its boundaries and playback settings without shifting other keys.</p><canvas class="wave" id="chop-wave"></canvas><div class="edit-fields"><label>Chop<select id="chop-index"></select></label><label>Start (s)<input id="chop-start" type="number" min="0" step="0.001"></label><label>End (s)<input id="chop-end" type="number" min="0" step="0.001"></label><label>Choke group<input id="chop-choke" type="number" min="0" max="3" value="0"></label><label>Playback point (s)<input id="chop-playpoint" type="number" min="0" step="0.001"></label><label>Direction<select id="chop-reverse"><option value="0">Forward</option><option value="1">Reverse</option></select></label><label>Cents<input id="chop-cents" type="number" min="-100" max="100" value="0"></label><label>Gain (%)<input id="chop-gain" type="number" min="1" max="1600" value="100" step="1"></label><label>Pan (left −100, right 100)<input id="chop-pan" type="number" min="-100" max="100" value="0" step="1"></label><label>Loop crossfade (ms)<input id="chop-xfade" type="number" min="0" max="8" value="0"></label><label>Pitch<input id="chop-pitch" type="number" min="-24" max="24" value="0"></label><label>Attack (ms)<input id="chop-attack" type="number" min="0" max="155" step="5" value="0"></label><label>Release (ms)<input id="chop-release" type="number" min="0" max="310" step="10" value="0"></label><label>Trigger<select id="chop-mode"><option value="0">Hold</option><option value="1">One-shot</option><option value="2">Latch</option></select></label><label>Loop<select id="chop-loop"><option value="1">On</option><option value="0">Off</option></select></label><label>Zoom<input id="chop-zoom" type="range" min="0" max="8" step="0.01" value="0"></label><output id="chop-cursor">Cursor 0.000 s</output><label>Transient sensitivity<input id="chop-sensitivity" type="number" min="0" max="100" value="50"></label><label>Copy from<select id="chop-copy"></select></label></div><div class="song-actions"><button id="chop-undo">Undo chop edit</button><button id="chop-redo">Redo chop edit</button><button id="chop-reset" data-bank>Reset all chops</button><label><input id="chop-audition" type="checkbox">Audition edits</label><button id="chop-apply" data-bank>Apply chop</button><button id="chop-play" data-bank>Preview chop</button><button id="chop-stop">Stop preview</button><button id="chop-point-cursor" data-bank>Start playback at cursor</button><button id="chop-point-reset" data-bank>Reset playback point</button><button id="chop-normalize" data-bank>Normalize chop</button><button id="chop-auto" data-bank>Detect transients</button><button id="chop-duplicate" data-bank>Duplicate</button><button id="chop-split" data-bank>Split</button><button id="chop-merge" data-bank>Merge previous</button><button id="chop-paste" data-bank>Copy settings</button><button id="chop-full" data-bank>Copy whole chop here</button><button id="chop-swap" data-bank>Swap selected with Copy from</button><button id="chop-move" data-bank>Move selected to Copy from key</button></div><p>Playback points, direction, cents, gain and crossfade require v0.5. Normalization changes gain without altering the audio. Crossfades overlap up to 8 ms and shorten each loop by that overlap. Release 0 uses the track default.</p><div class="edit-fields"><label>Song name (device: 8 characters)<input id="rename-song" maxlength="8"></label><button id="rename-apply" data-bank>Rename song</button></div>`;
  $("songs").after(block);
  const wave = new WaveEditor($("chop-wave"), (a, b) => {
    if(typeof wave.playPoint==='number'){wave.playPoint=Math.max(a,Math.min(b-1,wave.playPoint));$("chop-playpoint").value=(wave.playPoint/component(api.bank(),slot).h[5]).toFixed(5);}
    $("chop-start").value = (a / component(api.bank(), slot).h[5]).toFixed(5);
    $("chop-end").value = (b / component(api.bank(), slot).h[5]).toFixed(5);
    audition();
  });
  function select() {
    clearTimeout(auditionTimer);api.stop();
    const c = chops[chop];
    if (!c) return;
    const rate = component(api.bank(), slot).h[5];
    $("chop-start").value = (c.a / rate).toFixed(5);
    $("chop-end").value = (c.b / rate).toFixed(5);
    $("chop-pitch").value = c.pitch;
    $("chop-playpoint").value=((c.play?c.a+Math.floor((c.b-c.a)*c.play/65536):c.reverse?c.b-1:c.a)/rate).toFixed(5);
    $("chop-playpoint").dataset.original=$("chop-playpoint").value;
    $("chop-reverse").value=c.reverse||0;$("chop-cents").value=c.cents||0;$("chop-gain").value=((c.gain||256)*100/256).toFixed(2);$("chop-xfade").value=c.xfade||0;$("chop-pan").value=Math.round((c.pan||0)*100/((c.pan||0)<0?64:63));
    wave.playPoint=Number($("chop-playpoint").value)*rate;
    $("chop-choke").value = c.flags >> 14;
    $("chop-attack").value = ((c.flags >> 2) & 31) * 5;
    $("chop-release").value = ((c.flags >> 7) & 31) * 10;
    $("chop-mode").value =
      c.flags & 2
        ? 2
        : c.flags & 8192 || (c.flags & 1 && !(c.flags & 4096))
          ? 1
          : 0;
    $("chop-loop").value = c.flags & 1 ? 0 : 1;
    wave.set(pcm, c.a, c.b);
  }
  // An open chop page shows its waveform without being asked. The button stays, for when decoding failed.
  async function show() {
    const image = api.bank(), from = slot;
    if (pcm || !chops.length || !image || !$("chop-wave").offsetParent) return;
    try {
      const audio = await api.songAudio(from);
      if (!pcm && image === api.bank() && from === slot) { pcm = audio.pcm; wave.set(pcm, chops[chop].a, chops[chop].b); }
    } catch { /* the button reports it */ }
  }
  function refresh() {
    const image = api.bank();
    if (image !== loaded) {
      setTimeout(show);   // after an edit that brings its own audio back
      loaded = image;
      pcm = null;
      wave.set(null);
      if (image && component(image, slot)) {
        chops = songChops(image, slot);
        chop = Math.min(chop, chops.length - 1);
        $("chop-index").replaceChildren(
          ...chops.map((_, i) => new Option(`Chop ${i + 1}`, i)),
        );
        $("chop-index").value = chop;
        $("chop-copy").replaceChildren(
          ...chops.map((_, i) => new Option(`Chop ${i + 1}`, i)),
        );
        $("rename-song").value = inspect(image).songs[slot - 1].name;
        select();
      } else {
        chops = [];
        $("chop-index").replaceChildren();
      }
    }
    if (image) {
      const c = padSettings(image)[pad];
      $("pad-label").value = api.padName(pad);
      for (const k of ["pitch", "level", "decay", "choke"])
        $(`pad-${k}`).value = c[k];
    }
    renderPattern();
  }
  async function save(next, message) {
    const audio = pcm;
    await api.setBank(saveChops(api.bank(), slot, next));
    chops = next;
    pcm = audio;
    select();
    api.status(message);
  }
  $("chop-song").onchange = () => {
    slot = Number($("chop-song").value);
    chop = 0;
    loaded = null;
    refresh();
  };
  $("chop-index").onchange = () => {
    chop = Number($("chop-index").value);
    select();
  };
  $("load-chops").onclick = () =>
    api.run(async () => {
      const audio = await api.songAudio(slot);
      pcm = audio.pcm;
      select();
      api.status(`Loaded Song ${slot} waveform`);
    });
  wave.onCursorChange=p=>$("chop-cursor").textContent=`Cursor ${(p/(component(api.bank(),slot)?.h[5]||22050)).toFixed(3)} s`;
  wave.onViewChange=zoom=>$("chop-zoom").value=zoom;
  $("chop-zoom").oninput=()=>wave.setZoom(Number($("chop-zoom").value));
  function draftChop() {
      if (!chops[chop]) throw Error("Song is empty");
      const c = { ...chops[chop] },
        rate = component(api.bank(), slot).h[5],
        mode = Number($("chop-mode").value);
      c.a = Math.round(Number($("chop-start").value) * rate);
      c.b = Math.round(Number($("chop-end").value) * rate);
      c.pitch = Number($("chop-pitch").value);
      const defaultPoint=!chops[chop].play && $("chop-playpoint").value===$("chop-playpoint").dataset.original;
      const at=defaultPoint?(Number($("chop-reverse").value)?c.b-1:c.a):Math.round(Number($("chop-playpoint").value)*rate);
      if(!Number.isFinite(at)||at<c.a||at>=c.b)throw Error("Playback point must lie within the chop");
      c.play=defaultPoint?0:Math.min(65535,Math.max(0,Math.round((at-c.a)*65536/(c.b-c.a))));
      c.reverse=Number($("chop-reverse").value);c.cents=Number($("chop-cents").value);const percent=Number($("chop-gain").value);if(!Number.isFinite(percent)||percent<1||percent>1600)throw Error("Gain must be between 1 and 1600 percent");c.gain=Math.min(4095,Math.round(percent*256/100));c.xfade=Number($("chop-xfade").value);const pan=Number($("chop-pan").value);if(!Number.isFinite(pan)||Math.abs(pan)>100)throw Error("Pan must be between -100 and 100");c.pan=Math.round(pan*(pan<0?64:63)/100);
      for (const [id, max] of [
        ["chop-choke", 3],
        ["chop-attack", 155],
        ["chop-release", 310],
      ]) {
        const value = Number($(id).value);
        if (!Number.isFinite(value) || value < 0 || value > max)
          throw Error("Invalid chop envelope or choke group");
      }
      c.flags =
        (Number($("chop-choke").value) << 14) |
        (Number($("chop-loop").value) ? 0 : 1) |
        (mode === 2 ? 2 : mode === 1 ? 8192 : 4096) |
        (Math.round(Number($("chop-attack").value) / 5) << 2) |
        (Math.round(Number($("chop-release").value) / 10) << 7);
      const next=structuredClone(chops);next[chop]=c;
      saveChops(api.bank(),slot,next); // Validate the same rules before preview or apply.
      return c;
  }
  $("chop-apply").onclick=()=>api.run(async()=>{
    const next=structuredClone(chops);next[chop]=draftChop();
    await save(next,"Chop updated locally");
  });
  $("chop-play").onclick = () =>
    api.run(async () => {
      if (!pcm) pcm = (await api.songAudio(slot)).pcm;
      const c = draftChop();
      const rate=component(api.bank(),slot).h[5],loop=!(c.flags&1) && !(c.flags&8192),preview=chopPreview(pcm,c,rate,loop);
      await api.play(preview.pcm,rate,loop,wave,c.a,preview);
      api.status(`Playing chop ${chop + 1}`);
    });

  const audition=()=>{clearTimeout(auditionTimer);if($("chop-audition").checked)auditionTimer=setTimeout(()=>$("chop-play").click(),180);};
  block.addEventListener('input',event=>{if(event.target.id?.startsWith('chop-') && !['chop-zoom','chop-sensitivity'].includes(event.target.id))audition();});
  $("chop-stop").onclick=()=>{clearTimeout(auditionTimer);api.stop();};
  $("chop-undo").onclick=()=>api.history(false);
  $("chop-redo").onclick=()=>api.history(true);
  $("chop-reset").onclick=()=>api.run(async()=>{chop=0;await save(originalSongChops(api.bank(),slot),"Original chops restored; undo is available");});
  wave.onPlaybackChange=p=>{$("chop-playpoint").value=(p/(component(api.bank(),slot)?.h[5]||22050)).toFixed(5);audition();};
  $("chop-point-cursor").onclick=()=>{const c=chops[chop];if(!c)return;wave.playPoint=Math.max(c.a,Math.min(c.b-1,wave.cursor));wave.onPlaybackChange(wave.playPoint);wave.draw();};
  $("chop-point-reset").onclick=()=>api.run(async()=>{const next=structuredClone(chops);if(!next[chop])throw Error("Choose a chop");next[chop].play=0;await save(next,"Playback point reset");});
  $("chop-normalize").onclick=()=>api.run(async()=>{if(!pcm)pcm=(await api.songAudio(slot)).pcm;const next=structuredClone(chops),c=next[chop];if(!c)throw Error("Choose a chop");c.gain=normalizedGain(pcm,c.a,c.b);await save(next,"Chop normalized locally; source audio unchanged");});
  $("chop-auto").onclick = () =>
    api.run(async () => {
      if (!pcm) pcm = (await api.songAudio(slot)).pcm;
      if (
        !confirm(
          "Replace this song’s chop assignments with detected transients?",
        )
      )
        return;
      chop = 0;
      await save(
        scanChops(pcm, Number($("chop-sensitivity").value)),
        "Transient chops generated locally",
      );
    });
  for (const op of ["duplicate", "split", "merge", "paste", "full", "swap", "move"])
    $(`chop-${op}`).onclick = () =>
      api.run(async () => {
        if (!chops[chop]) throw Error("Song is empty");
        const next = structuredClone(chops),
          c = next[chop];
        if (op === "duplicate" || op === "split") {
          if (next.length >= 32) throw Error("32 chops maximum");
          const copy = { ...c };
          if (op === "split") {
            if (c.b - c.a < 128) throw Error("Chop is too short to split");
            copy.a = c.a + Math.floor((c.b - c.a) / 2);
            c.b = copy.a;
          }
          next.splice(chop + 1, 0, copy);
          chop++;
        } else if (op === "merge") {
          if (!chop) throw Error("Select a chop after the first");
          next[chop - 1].a = Math.min(next[chop - 1].a, c.a);
          next[chop - 1].b = Math.max(next[chop - 1].b, c.b);
          next.splice(chop, 1);
          chop--;
        } else {
          const source = next[Number($("chop-copy").value)];
          if(!source)throw Error("Choose a source chop");
          if(op==="swap") {const target=Number($("chop-copy").value);[next[chop],next[target]]=[next[target],next[chop]];chop=target;}
          else if(op==="move") {const target=Number($("chop-copy").value);next.splice(chop,1);next.splice(target,0,c);chop=target;}
          else if(op==="full")next[chop]={...source};
          else{for(const key of ["pitch","flags","play","reverse","cents","gain","xfade","pan"])c[key]=source[key]??0;}
        }
        await save(next, "Chops updated locally");
      });
  $("rename-apply").onclick = () =>
    api.run(async () => {
      await api.setBank(renameSong(api.bank(), slot, $("rename-song").value));
      api.status("Song renamed locally");
    });
  const pads = document.createElement("section");
  pads.className = "kit";
  pads.innerHTML = `<h2>Drum pad settings</h2><div class="edit-fields"><label>Pad<select id="pad-setting-index">${Array.from({ length: 16 }, (_, i) => `<option value="${i}">Pad ${i + 1}</option>`).join("")}</select></label><label>Copy to pad<select id="pad-copy-target">${Array.from({length:16},(_,i)=>`<option value="${i}">Pad ${i+1}</option>`).join("")}</select></label><label>Name<input id="pad-label" maxlength="128"></label><label>Pitch<input id="pad-pitch" type="number" min="-24" max="24"></label><label>Level<input id="pad-level" type="number" min="0" max="127"></label><label>Decay<input id="pad-decay" type="number" min="0" max="128"></label><label>Choke group<input id="pad-choke" type="number" min="0" max="4"></label></div><div class="song-actions"><button id="pad-settings-apply" data-bank>Apply pad settings</button><button id="pad-copy" data-bank>Copy pad to key</button><button id="pad-remove" data-bank>Remove pad</button><button id="pad-left" data-bank>Move pad left</button><button id="pad-right" data-bank>Move pad right</button></div><p>Decay 0 plays the full one-shot; 128 loops the pad while its key or step is held. Choke group 0 allows overlap. Removing a pad leaves a silent hit so later assignments keep their key numbers.</p>`;
  $("drum-settings-host").append(pads);
  $("pad-setting-index").onchange = () => {
    pad = Number($("pad-setting-index").value);
    refresh();
  };
  $("pad-settings-apply").onclick = () =>
    api.run(async () => {
      const label = $("pad-label").value;
      const settings = padSettings(api.bank());
      settings[pad] = Object.fromEntries(
        ["pitch", "level", "decay", "choke"].map((k) => [
          k,
          Number($(`pad-${k}`).value),
        ]),
      );
      await api.setBank(savePadSettings(api.bank(), settings));
      await api.setPadName(pad, label);
      api.status("Pad settings updated locally");
    });
  for (const direction of ["left", "right", "remove", "copy"])
    $(`pad-${direction}`).onclick = () =>
      api.run(async () => {
        const b = api.bank(),
          info = inspect(b),
          entries = Array.from({ length: info.pads }, (_, i) =>
            encodedPad(b, i),
          ),
          settings = padSettings(b);
        if (pad >= entries.length) throw Error("Pad is empty");
        if(direction === "copy") {
          const target=Number($("pad-copy-target").value);
          while(entries.length<=target)entries.push(new Int16Array(64));
          entries[target]=encodedPad(b,pad);settings[target]={...settings[pad]};
        } else if (direction === "remove") {
          entries[pad] = new Int16Array(64);
          settings[pad] = { pitch: 0, level: 127, decay: 0, choke: 0 };
        } else {
          const target = pad + (direction === "left" ? -1 : 1);
          if (target < 0 || target >= entries.length)
            throw Error("Cannot move beyond loaded pads");
          [entries[pad], entries[target]] = [entries[target], entries[pad]];
          [settings[pad], settings[target]] = [settings[target], settings[pad]];
          pad = target;
          $("pad-setting-index").value = pad;
        }
        await api.setBank(savePadSettings(replaceKit(b, entries), settings));
        api.status("Kit updated locally");
      });
  const patterns = document.createElement("section");
  patterns.className = "kit";
  patterns.innerHTML = `<h2>Pattern editor</h2><p>Open a full .pigeon session or back up the connected FM1. Edits are included when saving or restoring the session. Polyphonic steps retain their other notes when editing the first chop.</p><div class="edit-fields"><label>Pattern<select id="pattern-object"><option value="0">Current project</option>${["A", "B", "C", "D"].map((n, i) => `<option value="${i + 2}">Pattern ${n}</option>`).join("")}</select></label><label>Track<select id="pattern-track"><option value="0">Song 1</option><option value="1">Drums</option><option value="2">Song 2</option></select></label><label>Length<input id="pattern-length" type="number" min="1" max="64" value="16"></label><button id="pattern-length-apply">Apply length</button></div><div class="pattern-grid" id="pattern-grid"></div><div class="edit-fields"><label>Step<input id="pattern-step" type="number" min="1" max="64" value="1"></label><label>First chop / pad (0 = rest)<input id="pattern-chop" type="number" min="0" max="32"></label><label>Velocity<input id="pattern-velocity" type="number" min="1" max="127" value="100"></label><label>Probability (%)<input id="pattern-probability" type="number" min="0" max="100" value="100"></label><label>Step pitch<input id="pattern-pitch" type="number" min="-24" max="24" value="0"></label><label>Nudge (step /16)<input id="pattern-nudge" type="number" min="-8" max="7" value="0"></label><label>Condition<select id="pattern-condition"><option value="0">Always / probability</option><option value="1">Every second pass</option><option value="2">Every fourth pass</option><option value="3">First pass</option><option value="4">After first pass</option><option value="5">1:2</option><option value="6">2:2</option><option value="7">1:3</option><option value="8">2:3</option><option value="9">3:3</option><option value="10">1:4</option><option value="11">2:4</option><option value="12">3:4</option><option value="13">4:4</option><option value="14">Fill</option><option value="15">Not fill</option></select></label><label>Repeats<input id="pattern-repeats" type="number" min="1" max="4" value="1"></label></div><div class="song-actions"><button id="pattern-apply">Apply step</button><button id="pattern-clone">Copy current project to selected slot</button><button id="session-save">Save full session</button></div>`;
  block.after(patterns);
  function bytes() {
    const a = api.archive();
    if (!a) throw Error("Open or back up a full session first");
    const b = unb64(a.objects[object].data);
    if (!b.length)
      throw Error(
        "Empty pattern: copy the current project into this slot first",
      );
    return b;
  }
  function renderPattern() {
    const grid = $("pattern-grid");
    if (!grid) return;
    grid.replaceChildren();
    try {
      const p = project(bytes()),
        len = p.b[68 + track * p.stride + 29] - 64;
      $("pattern-length").value = len;
      for (let i = 0; i < len; i++) {
        const s = readStep(p, track, i),
          button = document.createElement("button");
        button.className = i === step ? "" : "secondary";
        button.textContent = `${i + 1} · ${s.n && s.time === 0 ? s.notes[0] - 59 : "—"}`;
        button.onclick = () => {
          step = i;
          $("pattern-step").value = i + 1;
          renderPattern();
        };
        grid.append(button);
      }
      const s = readStep(p, track, step);
      $("pattern-chop").value = s.n && s.time === 0 ? s.notes[0] - 59 : 0;
      $("pattern-velocity").value = s.velocity || 100;
      $("pattern-probability").value = s.probability;
      $("pattern-repeats").value = s.repeats;
      $("pattern-pitch").value = s.pitch;
      $("pattern-nudge").value = s.nudge;
      $("pattern-condition").value = s.condition;
    } catch {}
  }
  $("pattern-object").onchange = () => {
    object = Number($("pattern-object").value);
    step = 0;
    renderPattern();
  };
  $("pattern-track").onchange = () => {
    track = Number($("pattern-track").value);
    renderPattern();
  };
  $("pattern-step").onchange = () => {
    step = Math.max(0, Math.min(63, Number($("pattern-step").value) - 1));
    renderPattern();
  };
  $("pattern-apply").onclick = () =>
    api.run(async () => {
      const change = {
        chop: Number($("pattern-chop").value),
        velocity: Number($("pattern-velocity").value),
        probability: Number($("pattern-probability").value),
        repeats: Number($("pattern-repeats").value),
        pitch: Number($("pattern-pitch").value),
        nudge: Number($("pattern-nudge").value),
        condition: Number($("pattern-condition").value),
      };
      if (track === 1 && change.chop > 16) throw Error("Drums have 16 pads");
      await api.setArchive(
        updateObject(
          api.archive(),
          object,
          editStep(bytes(), track, step, change),
        ),
      );
      renderPattern();
      api.status("Pattern step updated locally");
    });
  $("pattern-length-apply").onclick = () =>
    api.run(async () => {
      await api.setArchive(
        updateObject(
          api.archive(),
          object,
          patternLength(bytes(), track, Number($("pattern-length").value)),
        ),
      );
      renderPattern();
      api.status("Pattern length updated locally");
    });
  $("pattern-clone").onclick = () =>
    api.run(async () => {
      if (!object) throw Error("Choose destination A–D");
      const a = api.archive();
      if (!a) throw Error("Open a session first");
      if (
        !confirm("Replace the selected local pattern with the current project?")
      )
        return;
      await api.setArchive(updateObject(a, object, unb64(a.objects[0].data)));
      renderPattern();
      api.status("Pattern copied locally");
    });
  $("session-save").onclick = () =>
    api.run(async () => {
      if (!api.archive()) throw Error("Open or back up a session first");
      api.saveArchive("pigeon-edited-session.pigeon", api.archive());
      api.status("Full session saved");
    });
  return { refresh, show };
}
