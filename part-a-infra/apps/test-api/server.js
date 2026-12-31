const express = require("express");
const os = require("os");

const app = express();
const PORT = Number(process.env.PORT) || 8080;

app.use(express.json());

let nextId = 3;
const items = [
  { id: 1, name: "Item 1", description: "Descripción del item 1" },
  { id: 2, name: "Item 2", description: "Descripción del item 2" },
];

app.get("/health", (req, res) => {
    res.status(200).json({
        status: "healthy",
        host: os.hostname(),
        timestamp: new Date().toISOString(),
    });
});

app.get("/items", (req, res) => {
  res.status(200).json({
    host: os.hostname(),
    count: items.length,
    data: items,
  });
});

app.get("/items/:id", (req, res) => {
  const id = Number(req.params.id);
  const item = items.find((i) => i.id === id);

  if (!item) {
    return res.status(404).json({ error: "Item no encontrado" });
  }

  const extraBytes = Math.min(Math.max(Number(req.query.pad) || 0, 0), 2 * 1024 * 1024);
  const respuesta = {
    id: item.id,
    name: item.name,
    description: item.description,
    host: os.hostname(),
  };
  if (extraBytes > 0) {
    respuesta.payload = "x".repeat(extraBytes);
  }

  return res.status(200).json(respuesta);

});

app.get("/private", (req, res) => {
    res.status(200).json({
        message: "Esta es una ruta privada",
        host: os.hostname(),
        timestamp: new Date().toISOString(),
    });
});

app.post("/items", (req, res) => {
  const { name, description } = req.body || {};

  if (!name || typeof name !== "string") {
    return res.status(400).json({ error: "El campo 'name' es obligatorio y debe ser texto" });
  }

  if (!description || typeof description !== "string") {
    return res.status(400).json({ error: "El campo 'description' es obligatorio y debe ser texto" });
  }

  const nueva = { id: nextId++, name, description };
  items.push(nueva);
  return res.status(201).json(nueva);
});

// 0.0.0.0 es totalmente obligatorio en docker y kubernetes, ya que de lo contrario no se podrá acceder desde fuera del contenedor
app.listen(PORT, "0.0.0.0", () => {
  console.log(`API escuchando en http://0.0.0.0:${PORT}`);
});