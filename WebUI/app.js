const pedal = document.getElementById("pedal");
const spoonPivot = document.getElementById("spoonPivot");
const spoonShadow = document.getElementById("spoonShadow");
const spoonGlintGroup = document.getElementById("spoonGlintGroup");
const led = document.getElementById("led");
const ccText = document.getElementById("ccText");
const pedalState = document.getElementById("pedalState");
const latchBtn = document.getElementById("latchBtn");
const polBtn = document.getElementById("polBtn");
const connectBtn = document.getElementById("connectBtn");
const statusDot = document.getElementById("statusDot");
const statusText = document.getElementById("statusText");
const kbSelect = document.getElementById("kbSelect");
const midiSelect = document.getElementById("midiSelect");

let latched = false;
let pointerPressed = false;
let pointerStartY = 0;
let pointerDragging = false;
let spacePressed = false;
let hardwarePressed = false;
let inverted = false;
let rawTravel = 0;
let currentCC = 0;
const pendingEvents = [];

function isAnyInputActive() {
  return pointerPressed || spacePressed || hardwarePressed;
}

function flushPendingEvents() {
  if (window.__JUCE__ && window.__JUCE__.backend) {
    while (pendingEvents.length > 0) {
      const item = pendingEvents.shift();
      window.__JUCE__.backend.emitEvent(item.name, item.payload);
    }
  }
}

function emitToHost(eventName, payload) {
  if (window.__JUCE__ && window.__JUCE__.backend) {
    flushPendingEvents();
    window.__JUCE__.backend.emitEvent(eventName, payload);
  } else if (window.pywebview && window.pywebview.api) {
    if (eventName === "sustainChanged" && typeof window.pywebview.api.set_sustain === "function") {
      window.pywebview.api.set_sustain(payload.value);
    }
  } else {
    pendingEvents.push({ name: eventName, payload });
  }
}

function applyPolarity(rawVal) {
  return inverted ? (127 - rawVal) : rawVal;
}

function applySpoonVisuals(ratio) {
  const angle = 18 - (ratio * 15);
  const zLift = 20 - (ratio * 7);
  spoonPivot.style.transform = `translateZ(${zLift}px) rotateX(${angle}deg)`;
  spoonShadow.style.transform = `translateZ(6px) translateY(${10 - (ratio * 7)}px) scale(${1 - (ratio * 0.06)})`;
  spoonShadow.style.opacity = `${0.88 - (ratio * 0.45)}`;
  spoonGlintGroup.setAttribute("transform", `translate(0, ${Math.round(ratio * 24)})`);
}

function updateReadoutVisuals(clampedRaw, nextCC) {
  rawTravel = clampedRaw;
  currentCC = nextCC;

  applySpoonVisuals(rawTravel / 127);

  const isDown = currentCC >= 64;
  led.classList.toggle("on", isDown);
  pedalState.textContent = isDown ? "PEDAL: DOWN" : "PEDAL: UP";
  pedalState.classList.toggle("down", isDown);
  ccText.textContent = `CC64: ${currentCC}`;
}

function renderPedal(newRawTravel, forceEmit = false) {
  const clampedRaw = Math.max(0, Math.min(127, Math.round(newRawTravel)));
  const nextCC = applyPolarity(clampedRaw);
  const travelChanged = clampedRaw !== rawTravel;
  const ccChanged = nextCC !== currentCC;

  updateReadoutVisuals(clampedRaw, nextCC);

  if (travelChanged || ccChanged || forceEmit) {
    emitToHost("sustainChanged", { value: currentCC, raw: rawTravel, inverted, latched });
  }
}

function setLatchButtonUI(isLatched) {
  latched = Boolean(isLatched);
  latchBtn.classList.toggle("active", latched);
  latchBtn.textContent = latched ? "Latch: ON" : "Latch: OFF";
}

function setPolarityButtonUI(isInverted) {
  inverted = Boolean(isInverted);
  polBtn.classList.toggle("active", inverted);
  polBtn.textContent = inverted ? "Pol: NC" : "Pol: NO";
}

function pressDown(source, e) {
  if (e && e.button !== undefined && e.button !== 0) return;

  if (latched) {
    setLatchButtonUI(false);
    pointerPressed = false;
    pointerDragging = false;
    spacePressed = false;
    hardwarePressed = false;
    renderPedal(0, true);
    return;
  }

  if (source === "pointer") {
    pointerPressed = true;
    pointerDragging = false;
    pointerStartY = e ? e.clientY : 0;
  } else if (source === "space") {
    spacePressed = true;
  } else if (source === "hardware") {
    hardwarePressed = true;
  }

  renderPedal(127);
}

function releaseSource(source) {
  if (source === "pointer") {
    if (!pointerPressed) return;
    pointerPressed = false;
    pointerDragging = false;
  } else if (source === "space") {
    if (!spacePressed) return;
    spacePressed = false;
  } else if (source === "hardware") {
    if (!hardwarePressed) return;
    hardwarePressed = false;
  }

  if (latched || isAnyInputActive()) return;
  renderPedal(0);
}

function toggleLatch() {
  setLatchButtonUI(!latched);
  if (!latched && !isAnyInputActive()) {
    renderPedal(0, true);
  } else if (latched) {
    renderPedal(127, true);
  } else {
    emitToHost("sustainChanged", { value: currentCC, raw: rawTravel, inverted, latched });
  }
}

function togglePolarity() {
  setPolarityButtonUI(!inverted);
  renderPedal(rawTravel, true);
}

function panicReset() {
  setLatchButtonUI(false);
  pointerPressed = false;
  pointerDragging = false;
  spacePressed = false;
  hardwarePressed = false;

  const wasInverted = inverted;
  setPolarityButtonUI(false);
  updateReadoutVisuals(0, 0);

  emitToHost("sustainChanged", {
    value: 0,
    raw: 0,
    inverted: false,
    latched: false,
    panic: true,
    previousInverted: wasInverted
  });
}

function setStatus(state, text) {
  statusText.textContent = text;
  statusDot.className = "dot";
  connectBtn.classList.remove("connected");

  if (state === "connected") {
    statusDot.classList.add("connected");
    connectBtn.classList.add("connected");
    connectBtn.textContent = "CONNECTED";
  } else if (state === "warning") {
    statusDot.classList.add("warning");
    connectBtn.textContent = "RECONNECT";
  } else {
    connectBtn.textContent = "CONNECT";
  }
}

function connectSystem() {
  const hidId = kbSelect.value;
  const midiId = midiSelect.value;
  emitToHost("connectDevices", { hidDeviceId: hidId, midiOutputId: midiId });

  if (!window.__JUCE__) {
    setStatus("connected", hidId === "window" ? "CONNECTED (LOCAL)" : "HID CONNECTED");
  }
}

function refreshDevices() {
  emitToHost("refreshDevices", {});
  if (!window.__JUCE__ && navigator.requestMIDIAccess) {
    navigator.requestMIDIAccess().then((access) => {
      const outputs = [{ id: "daw_thru", name: "DAW MIDI FX Out (Ch 1)" }];
      access.outputs.forEach((out) => outputs.push({ id: out.id, name: out.name }));
      window.updateDeviceLists(
        [
          { id: "window", name: "Window Focus (Spacebar)" },
          { id: "usb_hid_floor", name: "USB HID Floor Pedal (Usage 44)" }
        ],
        outputs
      );
    }).catch(() => {});
  }
}

window.updateDeviceLists = function(hidDevices, midiOutputs) {
  const prevKb = kbSelect.value;
  const prevMidi = midiSelect.value;

  kbSelect.innerHTML = "";
  (hidDevices || []).forEach((d) => {
    const opt = document.createElement("option");
    opt.value = d.id;
    opt.textContent = d.name;
    kbSelect.appendChild(opt);
  });
  if ([...kbSelect.options].some((o) => o.value === prevKb)) kbSelect.value = prevKb;

  midiSelect.innerHTML = "";
  (midiOutputs || []).forEach((m) => {
    const opt = document.createElement("option");
    opt.value = m.id;
    opt.textContent = m.name;
    midiSelect.appendChild(opt);
  });
  if ([...midiSelect.options].some((o) => o.value === prevMidi)) midiSelect.value = prevMidi;
};

window.syncHostState = function(state) {
  if (!state) return;

  if (state.hidId && [...kbSelect.options].some((o) => o.value === state.hidId)) {
    kbSelect.value = state.hidId;
  }
  if (state.midiOutId && [...midiSelect.options].some((o) => o.value === state.midiOutId)) {
    midiSelect.value = state.midiOutId;
  }

  setLatchButtonUI(Boolean(state.latched));
  setPolarityButtonUI(Boolean(state.inverted));

  const ccVal = typeof state.ccValue === "number" ? Math.max(0, Math.min(127, Math.round(state.ccValue))) : 0;
  const rawVal = inverted ? (127 - ccVal) : ccVal;
  hardwarePressed = Boolean(state.hardwareDown);
  updateReadoutVisuals(rawVal, ccVal);

  if (state.statusMessage) {
    setStatus(state.statusState || "connected", state.statusMessage);
  }
};

window.updateHostStatus = function(state, message) {
  setStatus(state, message);
  if (state === "warning" || state === "error" || state === "disconnected") {
    hardwarePressed = false;
    if (!latched && !isAnyInputActive()) {
      renderPedal(0);
    }
  }
};

window.onHardwarePedalEvent = function(isDown) {
  if (latched) return;
  const down = Boolean(isDown);
  hardwarePressed = down;
  const raw = down ? 127 : 0;
  const nextCC = applyPolarity(raw);
  updateReadoutVisuals(raw, nextCC);
};

pedal.addEventListener("pointerdown", (e) => {
  pedal.setPointerCapture(e.pointerId);
  pressDown("pointer", e);
});

pedal.addEventListener("pointermove", (e) => {
  if (!pointerPressed || latched) return;
  if (!pointerDragging) {
    if (Math.abs(e.clientY - pointerStartY) < 8) return;
    pointerDragging = true;
  }
  const rect = pedal.getBoundingClientRect();
  if (rect.height <= 0) return;
  const relY = Math.max(0, Math.min(1, (e.clientY - rect.top) / rect.height));
  const val = relY < 0.45 ? Math.round((relY / 0.45) * 90) : 127;
  renderPedal(val);
});

pedal.addEventListener("pointerup", () => releaseSource("pointer"));
pedal.addEventListener("pointercancel", () => releaseSource("pointer"));
window.addEventListener("blur", () => {
  if (!latched && (pointerPressed || spacePressed)) {
    pointerPressed = false;
    pointerDragging = false;
    spacePressed = false;
    if (!isAnyInputActive()) {
      renderPedal(0);
    }
  }
});

kbSelect.addEventListener("change", () => {
  if (kbSelect.value !== "window" && spacePressed) {
    releaseSource("space");
  }
});

function shouldHandleSpacebar(e) {
  if (e.code !== "Space" || kbSelect.value !== "window") return false;
  if (e.metaKey || e.ctrlKey || e.altKey) return false;
  const active = document.activeElement;
  if (active && ["BUTTON", "SELECT", "INPUT", "TEXTAREA", "A"].includes(active.tagName)) {
    return false;
  }
  return true;
}

window.addEventListener("keydown", (e) => {
  if (shouldHandleSpacebar(e) && !e.repeat) {
    e.preventDefault();
    pressDown("space", e);
  }
});

window.addEventListener("keyup", (e) => {
  if (e.code === "Space" && spacePressed) {
    e.preventDefault();
    releaseSource("space");
  }
});

window.addEventListener("DOMContentLoaded", flushPendingEvents);
updateReadoutVisuals(0, 0);
refreshDevices();
