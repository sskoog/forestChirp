# Date: 2026-07-05
# Description: Linear regression for ESP32-S3 battery voltage calibration (13.0V outlier omitted).
# Divider: 330k (high-side) + 100k (low-side) resistor divider.

import numpy as np

# Data points: Raw ADC (x) vs Real Voltage (y) (excluding 13.0V and 14.0V)
x = np.array([1592, 1864, 2139, 2403, 2680, 3288])
y = np.array([6.00, 7.00, 8.00, 9.00, 10.00, 12.00])

# Perform linear regression: y = m * x + c
m, c = np.polyfit(x, y, 1)

# Predict y values
y_pred = m * x + c

# Calculate R^2 coefficient
y_mean = np.mean(y)
ss_tot = np.sum((y - y_mean) ** 2)
ss_res = np.sum((y - y_pred) ** 2)
r2 = 1 - (ss_res / ss_tot)

# Calculate RMSE
rmse = np.sqrt(np.mean((y - y_pred) ** 2))

print(f"1st-Order Linear: y = {m:.8f}*x + {c:.8f}  (RMSE: {rmse*1000:.2f} mV)")
print(f"R2: {r2:.8f}\n")

print("Fitted Values & Errors:")
for xi, yi in zip(x, y):
    pred = m * xi + c
    error = (pred - yi) * 1000
    print(f"  Raw ADC: {xi} | Real: {yi:.2f} V | Pred: {pred:.3f} V | Error: {error:+.1f} mV")
