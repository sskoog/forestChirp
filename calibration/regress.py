# Date: 2026-07-05
# Description: Multi-order regression for ESP32-S3 battery voltage calibration.
# Divider: 330k (high-side) + 100k (low-side) resistor divider.

import numpy as np

# Data points: Raw ADC (x) vs Real Voltage (y)
x = np.array([1592, 1864, 2139, 2403, 2680, 3288, 3687])
y = np.array([6.00, 7.00, 8.00, 9.00, 10.00, 12.00, 13.00])

# Perform regressions
m, c = np.polyfit(x, y, 1)  # Linear
p2 = np.polyfit(x, y, 2)    # Quadratic
p3 = np.polyfit(x, y, 3)    # Cubic

# Predict y values
y_pred_lin = m * x + c
y_pred_p2 = np.polyval(p2, x)
y_pred_p3 = np.polyval(p3, x)

# Calculate RMSE
rmse_lin = np.sqrt(np.mean((y - y_pred_lin) ** 2))
rmse_p2 = np.sqrt(np.mean((y - y_pred_p2) ** 2))
rmse_p3 = np.sqrt(np.mean((y - y_pred_p3) ** 2))

print(f"1st-Order Linear:  y = {m:.8f}*x + {c:.8f}  (RMSE: {rmse_lin*1000:.2f} mV)")
print(f"2nd-Order Quadratic: y = {p2[0]:.10f}*x^2 + {p2[1]:.8f}*x + {p2[2]:.8f}  (RMSE: {rmse_p2*1000:.2f} mV)")
print(f"3rd-Order Cubic:     y = {p3[0]:.6e}*x^3 + {p3[1]:.6e}*x^2 + {p3[2]:.6e}*x + {p3[3]:.6f}  (RMSE: {rmse_p3*1000:.2f} mV)\n")

print("Cubic Fitted Values & Errors:")
for xi, yi in zip(x, y):
    pred = np.polyval(p3, xi)
    error = (pred - yi) * 1000
    print(f"  Raw ADC: {xi} | Real: {yi:.2f} V | Pred: {pred:.3f} V | Error: {error:+.1f} mV")
