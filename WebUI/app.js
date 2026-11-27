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
let pressed = false;
let inverted = false;
let rawTravel = 0;
let currentCC = 0;
const pendingEvents = [];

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

function renderPedal(newRawTravel, forceEmit = false) {
  const clampedRaw = Math.max(0, Math.min(127, Math.round(newRawTravel)));
  const nextCC = applyPolarity(clampedRaw);
  const travelChanged = clampedRaw !== rawTravel;
  const ccChanged = nextCC !== currentCC;

  rawTravel = clampedRaw;
  currentCC = nextCC;

  applySpoonVisuals(rawTravel / 127);

  const isDown = currentCC >= 64;
  led.classList.toggle("on", isDown);
  pedalState.textContent = isDown ? "PEDAL: DOWN" : "PEDAL: UP";
  pedalState.classList.toggle("down", isDown);
  ccText.textContent = `CC64: ${currentCC}`;

  if (travelChanged || ccChanged || forceEmit) {
    emitToHost("sustainChanged", { value: currentCC, raw: rawTravel, inverted });
  }
}

function pressDown(e) {
  if (e && e.button !== undefined && e.button !== 0) return;
  if (latched) {
    latched = false;
    latchBtn.classList.remove("active");
    latchBtn.textContent = "Latch: OFF";
    pressed = false;
    renderPedal(0);
    return;
  }
  pressed = true;
  renderPedal(127);
}

function releaseUp() {
  if (!pressed || latched) return;
  pressed = false;
  renderPedal(0);
}

function toggleLatch() {
  latched = !latched;
  latchBtn.classList.toggle("active", latched);
  latchBtn.textContent = latched ? "Latch: ON" : "Latch: OFF";
  if (!latched && !pressed) {
    renderPedal(0);
  } else if (latched) {
    renderPedal(127);
  }
}

function togglePolarity() {
  inverted = !inverted;
  polBtn.classList.toggle("active", inverted);
  polBtn.textContent = inverted ? "Pol: NC" : "Pol: NO";
  renderPedal(rawTravel, true);
}

function panicReset() {
  latched = false;
  pressed = false;
  latchBtn.classList.remove("active");
  latchBtn.textContent = "Latch: OFF";
  const wasInverted = inverted;
  inverted = false;
  polBtn.classList.remove("active");
  polBtn.textContent = "Pol: NO";
  rawTravel = 0;
  currentCC = 0;
  applySpoonVisuals(0);
  led.classList.remove("on");
  pedalState.textContent = "PEDAL: UP";
  pedalState.classList.remove("down");
  ccText.textContent = "CC64: 0";
  emitToHost("sustainChanged", { value: 0, raw: 0, inverted: false, panic: true, previousInverted: wasInverted });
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

window.updateHostStatus = function(state, message) {
  setStatus(state, message);
  if (state === "warning" || state === "error" || state === "disconnected") {
    if (!latched && pressed) {
      pressed = false;
      renderPedal(0);
    }
  }
};

window.onHardwarePedalEvent = function(isDown) {
  if (latched) return;
  pressed = Boolean(isDown);
  renderPedal(pressed ? 127 : 0);
};

pedal.addEventListener("pointerdown", (e) => {
  pedal.setPointerCapture(e.pointerId);
  pressDown(e);
});

pedal.addEventListener("pointermove", (e) => {
  if (!pressed || latched) return;
  const rect = pedal.getBoundingClientRect();
  if (rect.height <= 0) return;
  const relY = Math.max(0, Math.min(1, (e.clientY - rect.top) / rect.height));
  const val = relY < 0.45 ? Math.round((relY / 0.45) * 90) : 127;
  renderPedal(val);
});

pedal.addEventListener("pointerup", releaseUp);
pedal.addEventListener("pointercancel", releaseUp);
window.addEventListener("blur", () => {
  if (pressed && !latched) {
    releaseUp();
  }
});

window.addEventListener("keydown", (e) => {
  if (e.code === "Space" && !e.repeat) {
    e.preventDefault();
    pressDown(e);
  }
});
window.addEventListener("keyup", (e) => {
  if (e.code === "Space") {
    e.preventDefault();
    releaseUp();
  }
});

window.addEventListener("DOMContentLoaded", flushPendingEvents);
renderPedal(0, true);
refreshDevices();