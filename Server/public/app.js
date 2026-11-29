const $ = id => document.getElementById(id);


const language = document.documentElement.dataset.lang || "fr";

const translations = {
  fr: {
    online: "Serveur accessible",
    offline: "Serveur inaccessible",
    waiting: "En attente de mesures...",
    noData: "Aucune donnée disponible",
    temperature: "Température",
    humidity: "Humidité",
    pressure: "Pression",
    windSpeed: "Vitesse du vent",
    rainfall: "Précipitations (intensité)",
    errorMessage: "Impossible de récupérer les mesures. Nouvelle tentative automatique.",
    lastRecievedMeasure: "Dernière mesure reçue : "
  },

  de: {
    online: "Server erreichbar",
    offline: "Server nicht erreichbar",
    waiting: "Warte auf Messdaten...",
    noData: "Keine Daten verfügbar",
    temperature: "Temperatur",
    humidity: "Luftfeuchtigkeit",
    pressure: "Luftdruck",
    windSpeed: "Windgeschwindigkeit",
    rainfall: "Niederschlag (Intensität)",
    errorMessage: "Die Daten konnten nicht erreicht werden. Automatisches Aktualisieren...",
    lastRecievedMeasure: "Letzte Messung : "
  }
};

const t = translations[language] || translations.fr;

let measurements = [];

function setStatus(online, message) {
  const status = $("status");
  status.className = "status " + (online ? "online" : "offline");
  status.replaceChildren();

  const dot = document.createElement("span");
  dot.className = "dot";
  status.append(dot, document.createTextNode(message));
}

function formatDate(value) {
  const date = new Date(value);
  if (Number.isNaN(date.getTime())) return value;
  return date.toLocaleString("fr-CH");
}

function displayNumber(value, digits = 2) {
  return Number(value).toLocaleString("fr-CH", {
    minimumFractionDigits: digits,
    maximumFractionDigits: digits
  });
}

async function loadData() {
  try {
    const response = await fetch("/api/measurements?limit=500", {
      cache: "no-store"
    });

    if (!response.ok) throw new Error("Erreur serveur");

    measurements = await response.json();

    if (measurements.length > 0) {
      const latest = measurements[measurements.length - 1];

      $("temperature").textContent =
        displayNumber(latest.temperature);
      $("humidity").textContent =
        displayNumber(latest.humidity);
      $("pressure").textContent =
        displayNumber(latest.pressure, 1);
      $("wind-speed").textContent =
        displayNumber(latest.wind_speed);
      $("rainfall_intensity").textContent =
        displayNumber(latest.rainfall_intensity);
      $("rainfall").textContent =
        displayNumber(latest.rainfall);
      const directions = {
        1: "NO",
        2: "N",
        3: "NE",
        4: "E",
        5: "SE",
        6: "S",
        7: "SO",
        8: "O"
      };

      $("wind-direction").textContent =
        directions[latest.wind_direction] ?? "--";

      $("last-update").textContent =
        t.lastRecievedMeasure + formatDate(latest.timestamp);
    } else {
      $("temperature").textContent = "--";
      $("humidity").textContent = "--";
      $("pressure").textContent = "--";
      $("wind-speed").textContent = "--";
      $("wind-direction").textContent = "--";
      $("rainfall_intensity").textContent = "--";
      $("rainfall").textContent = "--";
      $("last-update").textContent =
        "Aucune mesure enregistrée pour le moment.";
    }

    renderTable();
    drawChart();
    setStatus(true, t.online);
  } catch (error) {
    setStatus(false, t.offline);
    $("last-update").textContent =
      t.errorMessage;
  }
}

function renderTable() {
  const body = $("history");
  body.replaceChildren();

  const recent = measurements.slice(-20).reverse();

  if (recent.length === 0) {
    const row = document.createElement("tr");
    const cell = document.createElement("td");
    cell.colSpan = 4;
    cell.textContent = "Aucune donnée disponible";
    row.append(cell);
    body.append(row);
    return;
  }

  for (const measurement of recent) {
    const row = document.createElement("tr");

    const values = [
      formatDate(measurement.timestamp),
      displayNumber(measurement.temperature),
      displayNumber(measurement.humidity),
      displayNumber(measurement.pressure, 1)
    ];

    for (const value of values) {
      const cell = document.createElement("td");
      cell.textContent = value;
      row.append(cell);
    }

    body.append(row);
  }
}

function drawChart() {
  const canvas = $("chart");
  const rect = canvas.getBoundingClientRect();
  if (!rect.width || !rect.height) return;

  const ratio = window.devicePixelRatio || 1;
  canvas.width = Math.round(rect.width * ratio);
  canvas.height = Math.round(rect.height * ratio);

  const ctx = canvas.getContext("2d");
  ctx.scale(ratio, ratio);

  const width = rect.width;
  const height = rect.height;

  ctx.clearRect(0, 0, width, height);

  const type = $("chartType").value;
  const config = {
    temperature: {
      label: "Température",
      unit: "°C",
      color: "#3478d4"
    },
    humidity: {
      label: "Humidité",
      unit: "%",
      color: "#159e95"
    },
    pressure: {
      label: "Pression",
      unit: "hPa",
      color: "#8965c9"
    },
    wind_speed: {
      label: "Vitesse du vent",
      unit: "km/h",
      color: "#d97706"
    },
    rainfall: {
      label: "Précipitations",
      unit: "mm/h",
      color: "#1684c7"
    }

  }[type];

  const points = measurements.filter(
    m => Number.isFinite(Number(m[type]))
  );

  if (points.length === 0) {
    ctx.fillStyle = "#748094";
    ctx.font = "14px system-ui";
    ctx.textAlign = "center";
    ctx.fillText("En attente de mesures...", width / 2, height / 2);
    return;
  }

  const values = points.map(m => Number(m[type]));
  let min = Math.min(...values);
  let max = Math.max(...values);

  // Garder un espace visible si toutes les valeurs sont identiques
  if (min === max) {
    const padding = Math.abs(min) * 0.05 || 1;
    min -= padding;
    max += padding;
  }

  const margin = { left: 54, right: 14, top: 25, bottom: 40 };
  const plotWidth = width - margin.left - margin.right;
  const plotHeight = height - margin.top - margin.bottom;

  const x = i => margin.left +
    (points.length === 1 ? 0.5 : i / (points.length - 1)) * plotWidth;

  const y = value => margin.top +
    (max - value) / (max - min) * plotHeight;

  // Grille et graduations verticales
  ctx.font = "11px system-ui";
  ctx.textAlign = "right";
  ctx.textBaseline = "middle";
  ctx.strokeStyle = "#e8edf4";
  ctx.fillStyle = "#748094";
  ctx.lineWidth = 1;

  for (let i = 0; i <= 4; i++) {
    const value = max - (max - min) * i / 4;
    const py = margin.top + plotHeight * i / 4;

    ctx.beginPath();
    ctx.moveTo(margin.left, py);
    ctx.lineTo(width - margin.right, py);
    ctx.stroke();

    ctx.fillText(displayNumber(value, 1), margin.left - 8, py);
  }

  // Courbe
  ctx.strokeStyle = config.color;
  ctx.lineWidth = 2;
  ctx.lineJoin = "round";
  ctx.beginPath();

  points.forEach((point, i) => {
    if (i === 0) ctx.moveTo(x(i), y(Number(point[type])));
    else ctx.lineTo(x(i), y(Number(point[type])));
  });

  ctx.stroke();

  // Repère de la dernière mesure
  const lastIndex = points.length - 1;
  ctx.fillStyle = config.color;
  ctx.beginPath();
  ctx.arc(x(lastIndex), y(values[lastIndex]), 4, 0, Math.PI * 2);
  ctx.fill();

  // Dates au début et à la fin de l'historique
  ctx.fillStyle = "#748094";
  ctx.font = "11px system-ui";
  ctx.textBaseline = "top";

  function shortDate(value) {
    return new Date(value).toLocaleString("fr-CH", {
      day: "2-digit",
      month: "2-digit",
      hour: "2-digit",
      minute: "2-digit"
    });
  }

  ctx.textAlign = "left";
  ctx.fillText(shortDate(points[0].timestamp), margin.left, height - 27);

  if (points.length > 1) {
    ctx.textAlign = "right";
    ctx.fillText(
      shortDate(points[lastIndex].timestamp),
      width - margin.right,
      height - 27
    );
  }

  ctx.textAlign = "left";
  ctx.textBaseline = "alphabetic";
  ctx.fillStyle = config.color;
  ctx.font = "bold 12px system-ui";
  ctx.fillText(
    `${config.label} · ${displayNumber(values[lastIndex])} ${config.unit}`,
    margin.left,
    14
  );
}

$("chartType").addEventListener("change", drawChart);
$("refresh").addEventListener("click", loadData);

let resizeTimer;
window.addEventListener("resize", () => {
  clearTimeout(resizeTimer);
  resizeTimer = setTimeout(drawChart, 100);
});

// Affichage initial et actualisation toutes les 30 secondes
loadData();
setInterval(loadData, 30000);
