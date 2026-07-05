# Date: 2026-07-05
# Description: First-order linear regression for ESP32-S3 battery voltage calibration.
# Divider: 330k (high-side) + 100k (low-side) resistor divider.

import numpy as np

# Data points: Raw ADC (x) vs Real Voltage (y)
x = np.array([1592, 1864, 2139, 2403, 2680, 3288, 3687])
y = np.array([6.00, 7.00, 8.00, 9.00, 10.00, 12.00, 13.00])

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

print(f"Slope (m): {m:.8f}")
print(f"Intercept (c): {c:.8f}")
print(f"R2: {r2:.8f}")
print(f"RMSE: {rmse:.8f} V\n")

print("Fitted Values:")
# Test values at measured points
for xi, yi in zip(x, y):
    pred = m * xi + c
    error = pred - yi
    print(f"Raw ADC: {xi} | Real: {yi:.2f} V | Pred: {pred:.3f} V | Error: {error:+.3f} V")
