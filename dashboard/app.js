
const WS_URL = "ws://localhost:1880/aqi/live";

let socket;

// Store each sensor separately using its node ID.
const sensors = {};

function calculateAQI(pm25) {
    const breakpoints = [
        { low: 0.0, high: 9.0, aqiLow: 0, aqiHigh: 50, category: "Good", className: "good" },
        { low: 9.1, high: 35.4, aqiLow: 51, aqiHigh: 100, category: "Moderate", className: "moderate" },
        { low: 35.5, high: 55.4, aqiLow: 101, aqiHigh: 150, category: "Unhealthy for Sensitive Groups", className: "unhealthy-sensitive" },
        { low: 55.5, high: 125.4, aqiLow: 151, aqiHigh: 200, category: "Unhealthy", className: "unhealthy" },
        { low: 125.5, high: 225.4, aqiLow: 201, aqiHigh: 300, category: "Very Unhealthy", className: "very-unhealthy" },
        { low: 225.5, high: 325.4, aqiLow: 301, aqiHigh: 500, category: "Hazardous", className: "hazardous" }
    ];

    const concentration = Math.floor(pm25 * 10) / 10;

    for (const bp of breakpoints) {
        if (concentration >= bp.low && concentration <= bp.high) {
            const aqi =
                ((bp.aqiHigh - bp.aqiLow) / (bp.high - bp.low)) *
                (concentration - bp.low) + bp.aqiLow;

            return {
                value: Math.round(aqi),
                category: bp.category,
                className: bp.className
            };
        }
    }

    if (concentration > 325.4) {
        return {
            value: 500,
            category: "Hazardous",
            className: "hazardous"
        };
    }

    return {
        value: "--",
        category: "Invalid reading",
        className: ""
    };
}

// Prevent sensor values from being interpreted as HTML.
function escapeHTML(value) {
    return String(value ?? "--").replace(/[&<>"']/g, character => ({
        "&": "&amp;",
        "<": "&lt;",
        ">": "&gt;",
        '"': "&quot;",
        "'": "&#39;"
    })[character]);
}

// Create or update one sensor's information.
function updateSensor(data) {
    if (!data.node) {
        console.warn("Sensor message has no node ID:", data);
        return;
    }

    const node = data.node;

    if (!sensors[node]) {
        sensors[node] = {
            node: node,
            zone: data.zone || "--",
            role: data.role || "--",
            status: "online",
            pm25: "--",
            no2: "--",
            temp: "--",
            hum: "--",
            seq: "--",
            timestamp: null
        };
    }

    const sensor = sensors[node];

    sensor.zone = data.zone ?? sensor.zone;
    sensor.role = data.role ?? sensor.role;

    if (typeof data.pm25 === "number") sensor.pm25 = data.pm25;
    if (typeof data.no2 === "number") sensor.no2 = data.no2;
    if (typeof data.temp === "number") sensor.temp = data.temp;
    if (typeof data.hum === "number") sensor.hum = data.hum;

    sensor.seq = data.seq ?? sensor.seq;
    sensor.timestamp = data.timestamp ?? sensor.timestamp;

    // Receiving telemetry means the sensor is communicating.
    sensor.status = "online";

    renderSensors();

    if (sensor.timestamp) {
        const date = new Date(sensor.timestamp * 1000);

        document.getElementById("lastUpdated").textContent =
            "Last updated: " + date.toLocaleString();
    }
}

// Update an individual sensor's online/offline status.
function updateSensorStatus(data) {
    const parts = data.topic.split("/");

    // Expected topic: aq/zone/role/node/status
    if (parts.length !== 5) {
        console.warn("Unexpected sensor status topic:", data.topic);
        return;
    }

    const node = parts[3];

    if (!sensors[node]) {
        sensors[node] = {
            node: node,
            zone: parts[1],
            role: parts[2],
            status: data.status,
            pm25: "--",
            no2: "--",
            temp: "--",
            hum: "--",
            seq: "--",
            timestamp: null
        };
    } else {
        sensors[node].status = data.status;
    }

    renderSensors();
}

// Display all sensors separately.
function renderSensors() {
    const container = document.getElementById("sensorContainer");

    const sensorList = Object.values(sensors);

    if (sensorList.length === 0) {
        container.innerHTML = "<p>Waiting for sensor data...</p>";
        return;
    }

    container.innerHTML = sensorList.map(sensor => {
        const result =
            typeof sensor.pm25 === "number"
                ? calculateAQI(sensor.pm25)
                : { value: "--", category: "Waiting for data", className: "" };

        const statusClass =
            sensor.status === "online" ? "online" : "offline";

        const statusText =
            sensor.status === "online" ? "Online" : "Offline";

        return `
            <article class="sensor-panel">
                <div class="sensor-heading">
                    <h3>${escapeHTML(sensor.node)}</h3>
                    <span class="sensor-status ${statusClass}">
                        ${statusText}
                    </span>
                </div>

                <p class="sensor-details">
                    Zone: ${escapeHTML(sensor.zone)} |
                    Role: ${escapeHTML(sensor.role)} |
                    Sequence: ${escapeHTML(sensor.seq)}
                </p>

                <div class="readings">
                    <div class="card">
                        <h4>PM2.5</h4>
                        <p>${escapeHTML(sensor.pm25)}</p>
                        <span>µg/m³</span>
                    </div>

                    <div class="card">
                        <h4>NO₂</h4>
                        <p>${escapeHTML(sensor.no2)}</p>
                        <span>µg/m³</span>
                    </div>

                    <div class="card">
                        <h4>Temperature</h4>
                        <p>${escapeHTML(sensor.temp)}</p>
                        <span>°C</span>
                    </div>

                    <div class="card">
                        <h4>Humidity</h4>
                        <p>${escapeHTML(sensor.hum)}</p>
                        <span>%</span>
                    </div>
                </div>

                <div class="sensor-aqi ${result.className}">
                    <h4>PM2.5-based AQI Estimate</h4>
                    <p class="aqi-value">${result.value}</p>
                    <p class="aqi-category">${result.category}</p>
                    <small>Instant estimate, not an official 24-hour AQI.</small>
                </div>
            </article>
        `;
    }).join("");
}

// Connect to Node-RED WebSocket.
function connectWebSocket() {
    // Reconnect after an unexpected WebSocket connection failure.
    socket = new WebSocket(WS_URL);

    socket.onopen = () => {
        console.log("Connected to live AQI server.");

        const status = document.getElementById("connectionStatus");
        status.textContent = "Connected";
        status.className = "online";
    };

    socket.onmessage = (event) => {
        try {
            const data = JSON.parse(event.data);

            // Handle physical sensor status messages.
            if (data.type === "status") {
                if (data.status === "online" || data.status === "offline") {
                    updateSensorStatus(data);
                }

                console.log("Sensor status:", data.status, data.topic);
                return;
            }

            // Handle normal telemetry messages.
            updateSensor(data);

            console.log("Sensor reading received:", data);

        } catch (error) {
            console.error("Could not process WebSocket message:", error);
        }
    };

    socket.onclose = () => {
        const status = document.getElementById("connectionStatus");
        status.textContent = "Disconnected - Reconnecting...";
        status.className = "offline";

        Object.values(sensors).forEach(sensor => {
            sensor.status = "offline";
        });

        renderSensors();

        setTimeout(connectWebSocket, 3000);
    };

    socket.onerror = (error) => {
        console.error("WebSocket error:", error);
        socket.close();
    };
}

connectWebSocket();

// Load and display historical PM2.5 data.
async function loadHistoryChart() {
    try {
        const response = await fetch("http://localhost:1880/aqi/history");

        if (!response.ok) {
            throw new Error("History API request failed");
        }

        const readings = await response.json();

        const canvas = document.getElementById("pm25Chart");
        const ctx = canvas.getContext("2d");

        const width = canvas.width;
        const height = canvas.height;

        ctx.clearRect(0, 0, width, height);

        if (!readings.length) {
            ctx.font = "18px Arial";
            ctx.fillStyle = "#64748b";
            ctx.fillText("No historical data available", 250, 150);
            return;
        }

        const padding = 65;
        const values = readings.map(item => item.value);

        const minValue = Math.min(...values) - 10;
        const maxValue = Math.max(...values) + 10;
        const range = Math.max(maxValue - minValue, 1);

        ctx.font = "13px Arial";
        ctx.fillStyle = "#64748b";
        ctx.strokeStyle = "#e2e8f0";
        ctx.lineWidth = 1;

        for (let i = 0; i <= 4; i++) {
            const y = padding + i * (height - 2 * padding) / 4;
            const label = (maxValue - i * range / 4).toFixed(0);

            ctx.beginPath();
            ctx.moveTo(padding, y);
            ctx.lineTo(width - 20, y);
            ctx.stroke();

            ctx.fillText(label, 15, y + 4);
        }

        ctx.strokeStyle = "#0f766e";
        ctx.lineWidth = 3;
        ctx.beginPath();

        readings.forEach((item, index) => {
            const x = padding +
                index * (width - padding - 25) /
                Math.max(readings.length - 1, 1);

            const y = padding +
                ((maxValue - item.value) / range) *
                (height - 2 * padding);

            if (index === 0) {
                ctx.moveTo(x, y);
            } else {
                ctx.lineTo(x, y);
            }
        });

        ctx.stroke();

        readings.forEach((item, index) => {
            const x = padding +
                index * (width - padding - 25) /
                Math.max(readings.length - 1, 1);

            const y = padding +
                ((maxValue - item.value) / range) *
                (height - 2 * padding);

            ctx.fillStyle = "#0f766e";
            ctx.beginPath();
            ctx.arc(x, y, 4, 0, Math.PI * 2);
            ctx.fill();
        });

        ctx.fillStyle = "#334155";
        ctx.font = "bold 14px Arial";
        ctx.fillText("PM2.5 (µg/m³)", padding, 25);

        ctx.font = "12px Arial";
        ctx.fillStyle = "#64748b";
        ctx.fillText("Historical readings", width - 160, height - 12);

        console.log("Historical chart loaded:", readings.length, "readings");

    } catch (error) {
        console.error("Could not load historical chart:", error);
    }
}

loadHistoryChart();
setInterval(loadHistoryChart, 30000);
