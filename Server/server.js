
const express = require("express");
const Database = require("better-sqlite3");
const path = require("path");

const app = express();
const PORT = 3000;

// Base de donnees persistante dans le dossier du projet
const db = new Database(path.join(__dirname, "meteo.db"));

db.pragma("journal_mode = WAL");

db.exec(`
  CREATE TABLE IF NOT EXISTS measurements (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    timestamp TEXT NOT NULL DEFAULT (
      strftime('%Y-%m-%dT%H:%M:%fZ', 'now')
    ),
    temperature REAL NOT NULL,
    humidity REAL NOT NULL,
    pressure REAL NOT NULL
  );

  CREATE INDEX IF NOT EXISTS idx_measurements_timestamp
  ON measurements(timestamp);
`);


 
// Ajouter les colonnes météo si elles n'existent pas encore
const columns = [
  ["wind_speed", "REAL"],
  ["wind_direction", "INTEGER"],
  ["rainfall_intensity", "REAL"],
  ["rainfall", "REAL"]
];

for (const [name, type] of columns) {
  const exists = db.prepare("PRAGMA table_info(measurements)")
    .all()
    .some(column => column.name === name);

  if (!exists) {
    db.exec(`ALTER TABLE measurements ADD COLUMN ${name} ${type}`);
  }
}


app.use(express.json({ limit: "10kb" }));

// Page française par défaut
app.get("/", (req, res) => {
  res.sendFile(path.join(__dirname, "public", "index-de.html"));
});

// Page allemande
app.get("/fr", (req, res) => {
  res.sendFile(path.join(__dirname, "public", "index-fr.html"));
});

// Fichiers communs : JavaScript, CSS, etc.
app.use(express.static(path.join(__dirname, "public")));



const insertMeasurement = db.prepare(`
  INSERT INTO measurements (
    temperature,
    humidity,
    pressure,
    wind_speed,
    wind_direction,
    rainfall_intensity,
    rainfall
  )
  VALUES (
    @temperature,
    @humidity,
    @pressure,
    @wind_speed,
    @wind_direction,
    @rainfall_intensity,
    @rainfall
  )
`);


const getLatest = db.prepare(`
  SELECT * FROM measurements
  ORDER BY id DESC LIMIT 1
`);

const getHistory = db.prepare(`
  SELECT * FROM (
    SELECT * FROM measurements
    ORDER BY id DESC LIMIT ?
  )
  ORDER BY id ASC
`);

// Reception des donnees de l'ESP32
app.post("/api/measurements", (req, res) => {
  const {
      temperature,
      humidity,
      pressure,
      wind_speed,
      wind_direction,
      rainfall_intensity,
      rainfall
    } = req.body || {};

  const values = [
      temperature,
      humidity,
      pressure,
      wind_speed,
      wind_direction,
      rainfall_intensity,
      rainfall
    ];

  if (!values.every(
    value => typeof value === "number" && Number.isFinite(value)
  )) {
    return res.status(400).json({
      error: "erreur lors du transfert de donnees"
    });
  }

  
    if (
      temperature < -50 || temperature > 100 ||
      humidity < 0 || humidity > 100 ||
      pressure < 300 || pressure > 1200 ||
      wind_speed < 0 || wind_speed > 300 ||
      rainfall < 0 ||
      !Number.isInteger(wind_direction) ||
      wind_direction < 1 || wind_direction > 8
    ){
    return res.status(400).json({
      error: "Mesures hors des limites autorisees"
    });
  }

  try {
    const result = insertMeasurement.run({
      temperature,
      humidity,
      pressure,
      wind_speed,
      wind_direction,
      rainfall_intensity,
      rainfall
    });

    console.log(
      new Date().toISOString(),
      `T=${temperature.toFixed(2)} °C`,
      `H=${humidity.toFixed(2)} %`,
      `P=${pressure.toFixed(2)} hPa`,
      `Vent=${wind_speed.toFixed(2)} km/h`,
      `Direction=${wind_direction}`,
      `Pluie (intensité)=${rainfall_intensity.toFixed(2)} mm/h`,
      `Pluie (quantité)=${rainfall.toFixed(2)} mm`
    );

    res.status(201).json({
      success: true,
      id: Number(result.lastInsertRowid)
    });
  } catch (error) {
    console.error("Erreur SQLite :", error);
    res.status(500).json({ error: "Erreur de stockage" });
  }
});

// Derniere mesure
app.get("/api/latest", (req, res) => {
  res.json(getLatest.get() || null);
});

// Historique : 500 mesures maximum par defaut
app.get("/api/measurements", (req, res) => {
  const requested = Number.parseInt(req.query.limit, 10);
  const limit = Number.isInteger(requested)
    ? Math.max(1, Math.min(requested, 5000))
    : 500;

  res.json(getHistory.all(limit));
});

// Le serveur ecoute sur le reseau local
app.listen(PORT, "0.0.0.0", () => {
  console.log(`Station meteo demarree sur le port ${PORT}`);
  console.log(`Page web : http://IP_DU_RASPBERRY:${PORT}`);
});

// Fermer proprement la base en cas d'arret
function shutdown() {
  db.close();
  process.exit(0);
}

process.on("SIGINT", shutdown);
process.on("SIGTERM", shutdown);
