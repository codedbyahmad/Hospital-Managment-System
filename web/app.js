"use strict";

const state = {
  patients: [],
};

const patientRows = document.querySelector("#patient-rows");
const roomGrid = document.querySelector("#room-grid");
const patientDialog = document.querySelector("#patient-dialog");
const patientForm = document.querySelector("#patient-form");
const roomDialog = document.querySelector("#room-dialog");
const roomForm = document.querySelector("#room-form");
const roomSelect = roomForm.elements.room;
const floorSelect = roomForm.elements.floor;
const toast = document.querySelector("#toast");
let toastTimer;

async function request(path, options = {}) {
  const response = await fetch(path, {
    ...options,
    headers: {
      ...(options.body ? { "Content-Type": "application/json" } : {}),
      ...options.headers,
    },
  });

  let result = {};
  try {
    result = await response.json();
  } catch {
    throw new Error("The server returned an unreadable response.");
  }

  if (!response.ok) {
    throw new Error(result.error || `Request failed (${response.status}).`);
  }
  return result;
}

function makeElement(tag, className, text) {
  const element = document.createElement(tag);
  if (className) element.className = className;
  if (text !== undefined) element.textContent = text;
  return element;
}

function patientLocation(patient) {
  if (patient.floor === null || patient.room === null) return "Unassigned";
  return `Floor ${patient.floor + 1} · Room ${patient.room + 1}`;
}

function renderPatients() {
  const query = document.querySelector("#patient-search").value.trim().toLowerCase();
  const visiblePatients = state.patients.filter((patient) =>
    [patient.id, patient.name, patient.gender, patient.disease, patientLocation(patient)]
      .join(" ")
      .toLowerCase()
      .includes(query),
  );

  patientRows.replaceChildren();
  if (visiblePatients.length === 0) {
    const row = makeElement("tr");
    const cell = makeElement(
      "td",
      "empty-state",
      state.patients.length === 0 ? "No patients yet. Add a patient to get started." : "No matching patients.",
    );
    cell.colSpan = 7;
    row.append(cell);
    patientRows.append(row);
    return;
  }

  for (const patient of visiblePatients) {
    const row = makeElement("tr");
    const values = [
      `PT-${String(patient.id).padStart(4, "0")}`,
      patient.name,
      String(patient.age),
      patient.gender,
      patient.disease,
      patientLocation(patient),
    ];

    values.forEach((value, index) => {
      const cell = makeElement("td", index === 0 ? "patient-id" : "", value);
      row.append(cell);
    });

    const actions = makeElement("td", "row-actions");
    const roomButton = makeElement(
      "button",
      "action-button",
      patient.floor === null ? "Assign room" : "Change room",
    );
    roomButton.type = "button";
    roomButton.addEventListener("click", () => openRoomDialog(patient));

    const dischargeButton = makeElement("button", "action-button danger", "Discharge");
    dischargeButton.type = "button";
    dischargeButton.addEventListener("click", () => dischargePatient(patient));
    actions.append(roomButton, dischargeButton);
    row.append(actions);
    patientRows.append(row);
  }
}

function renderRooms() {
  roomGrid.replaceChildren();
  for (let floor = 0; floor < 3; floor += 1) {
    const floorCard = makeElement("article", "floor-card");
    const occupied = state.patients.filter((patient) => patient.floor === floor).length;
    const heading = makeElement("div", "floor-heading");
    heading.append(
      makeElement("h3", "", `Floor ${floor + 1}`),
      makeElement("span", "", `${occupied} / 4 occupied`),
    );

    const roomList = makeElement("div", "room-list");
    for (let room = 0; room < 4; room += 1) {
      const patient = state.patients.find(
        (item) => item.floor === floor && item.room === room,
      );
      const roomCard = makeElement(
        "div",
        patient ? "room occupied-room" : "room",
      );
      roomCard.append(
        makeElement("span", "", `Room ${room + 1}`),
        makeElement("b", "", patient ? patient.name : "Available"),
      );
      roomList.append(roomCard);
    }

    floorCard.append(heading, roomList);
    roomGrid.append(floorCard);
  }
}

function renderSummary() {
  const occupied = state.patients.filter((patient) => patient.floor !== null).length;
  document.querySelector("#total-patients").textContent = String(state.patients.length);
  document.querySelector("#occupied-rooms").textContent = String(occupied);
  document.querySelector("#available-rooms").textContent = String(12 - occupied);
}

function setConnectionStatus(connected) {
  const status = document.querySelector("#connection-status");
  status.classList.toggle("offline", !connected);
  status.lastChild.textContent = connected ? " Connected" : " Server offline";
}

function showToast(message, isError = false) {
  window.clearTimeout(toastTimer);
  toast.textContent = message;
  toast.classList.toggle("error", isError);
  toast.hidden = false;
  toastTimer = window.setTimeout(() => {
    toast.hidden = true;
  }, 4500);
}

async function refresh() {
  const result = await request("/api/patients");
  state.patients = result.patients;
  setConnectionStatus(true);
  renderPatients();
  renderRooms();
  renderSummary();
}

function populateRoomOptions() {
  const floor = Number(floorSelect.value);
  const patientId = Number(roomForm.elements.patientId.value);
  const currentPatient = state.patients.find((patient) => patient.id === patientId);
  roomSelect.replaceChildren();

  const availableRooms = [];
  for (let room = 0; room < 4; room += 1) {
    const occupant = state.patients.find(
      (patient) => patient.floor === floor && patient.room === room,
    );
    if (!occupant || occupant.id === patientId) availableRooms.push(room);
  }

  for (const room of availableRooms) {
    const option = makeElement("option", "", `Room ${room + 1}`);
    option.value = String(room);
    if (currentPatient?.floor === floor && currentPatient.room === room) {
      option.selected = true;
    }
    roomSelect.append(option);
  }

  const submitButton = roomForm.querySelector('button[type="submit"]');
  submitButton.disabled = availableRooms.length === 0;
  if (availableRooms.length === 0) {
    const option = makeElement("option", "", "No rooms available on this floor");
    option.value = "";
    roomSelect.append(option);
  }
}

function openRoomDialog(patient) {
  roomForm.elements.patientId.value = String(patient.id);
  document.querySelector("#room-patient-label").textContent =
    `${patient.name} · PT-${String(patient.id).padStart(4, "0")}`;
  floorSelect.value = String(patient.floor ?? 0);
  populateRoomOptions();
  roomDialog.showModal();
}

async function dischargePatient(patient) {
  const label = `PT-${String(patient.id).padStart(4, "0")} (${patient.name})`;
  if (!window.confirm(`Discharge ${label} and remove this record?`)) return;

  try {
    await request(`/api/patients/${patient.id}`, { method: "DELETE" });
    await refresh();
    showToast(`${label} discharged.`);
  } catch (error) {
    showToast(error.message, true);
  }
}

document.querySelector("#add-patient-button").addEventListener("click", () => {
  patientDialog.showModal();
});

document.querySelectorAll("[data-close]").forEach((button) => {
  button.addEventListener("click", () => {
    document.querySelector(`#${button.dataset.close}`).close();
  });
});

document.querySelector("#patient-search").addEventListener("input", renderPatients);

patientForm.addEventListener("submit", async (event) => {
  event.preventDefault();
  const values = new FormData(patientForm);
  const patient = {
    name: values.get("name"),
    age: Number(values.get("age")),
    gender: values.get("gender"),
    disease: values.get("disease"),
  };

  try {
    await request("/api/patients", {
      method: "POST",
      body: JSON.stringify(patient),
    });
    patientForm.reset();
    patientDialog.close();
    await refresh();
    showToast("Patient added.");
  } catch (error) {
    showToast(error.message, true);
  }
});

floorSelect.addEventListener("change", populateRoomOptions);

roomForm.addEventListener("submit", async (event) => {
  event.preventDefault();
  const patientId = Number(roomForm.elements.patientId.value);
  const assignment = {
    floor: Number(floorSelect.value),
    room: Number(roomSelect.value),
  };

  try {
    await request(`/api/patients/${patientId}/room`, {
      method: "PUT",
      body: JSON.stringify(assignment),
    });
    roomDialog.close();
    await refresh();
    showToast("Room assignment saved.");
  } catch (error) {
    showToast(error.message, true);
  }
});

refresh().catch((error) => {
  setConnectionStatus(false);
  patientRows.replaceChildren();
  const row = makeElement("tr");
  const cell = makeElement("td", "empty-state", error.message);
  cell.colSpan = 7;
  row.append(cell);
  patientRows.append(row);
  showToast("Could not connect to the local server. Start the server and reload.", true);
});
