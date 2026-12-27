# PM2.5 forecast, 3 hours ahead

Data: CAMS modelled values for Lahore via Open-Meteo (not sensor readings).
Hours: 34800, missing: 0, filled by interpolation: 0.
Input: last 6 hourly values and hour of day.
Samples: train 21880 (to Jun 2025), validation 4407 (Jul-Dec 2025), test 8487 (2026).

| Method | MAE (ug/m3) | RMSE (ug/m3) |
|---|---|---|
| No change (baseline) | 16.72 | 25.89 |
| Linear regression | 14.13 | 21.13 |
| Neural network 8-16-8-1 | 11.75 | 17.31 |

Lowest MAE: Neural network 8-16-8-1.
Network size: 289 parameters (1156 bytes as float32).
