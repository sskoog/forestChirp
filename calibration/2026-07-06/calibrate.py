import numpy as np
import matplotlib.pyplot as plt

# Calibration data
# X: ESP32-Calibrated Millivolts (read from [Battery] ESP32-Cal log)
# Y: Actual supply voltage in Volts measured by multimeter
x = np.array([988.0, 1166.0, 1517.0, 1872.0, 2046.0, 2227.0, 2400.0]) # mV
y = np.array([6.00, 7.00, 9.00, 11.00, 12.00, 13.00, 14.00]) # V

# Convert mV to Volts on the ADC pin
x_volts = x / 1000.0

# Fit linear regression: Y = m * X_volts + c
m, c = np.polyfit(x_volts, y, 1)

# Predict values
y_pred = m * x_volts + c

# Calculate RMSE
rmse = np.sqrt(np.mean((y - y_pred) ** 2))

print(f"Slope (m): {m:.6f}")
print(f"Intercept (c): {c:.6f}")
print(f"RMSE: {rmse:.6f} V")

# Generate plot
plt.figure(figsize=(8, 6), dpi=150)
plt.style.use('seaborn-v0_8-whitegrid' if 'seaborn-v0_8-whitegrid' in plt.style.available else 'default')

# Plot data points
plt.scatter(x_volts, y, color='#d95f02', s=80, zorder=5, label='Measured Data Points')

# Plot regression line
x_line = np.linspace(0.9, 2.5, 100)
y_line = m * x_line + c
plt.plot(x_line, y_line, color='#7570b3', linewidth=2.5, zorder=4, 
         label=f'Fitted Line: V_act = {m:.4f} * V_pin + {c:.4f}')

plt.title('Voltage Telemetry Calibration (Node A)', fontsize=14, fontweight='bold', pad=15)
plt.xlabel('ESP32 Calibrated Pin Voltage (V)', fontsize=12)
plt.ylabel('Actual Supply Voltage (V)', fontsize=12)
plt.xlim(0.9, 2.5)
plt.ylim(5.5, 15.0)

# Display regression formula and RMSE on the plot
text_str = f"Regression Formula:\n$V_{{actual}} = {m:.4f} \\cdot V_{{pin}} + {c:.4f}$\n\nRMSE = {rmse:.4f} V"
plt.gca().text(0.1, 0.7, text_str, transform=plt.gca().transAxes, fontsize=11,
            bbox=dict(boxstyle='round,pad=0.5', facecolor='#f7f7f7', edgecolor='#cccccc', alpha=0.9))

plt.legend(loc='lower right', fontsize=11)
plt.tight_layout()

# Save plot to artifacts directory
plot_path = r"C:\Users\stefa\.gemini\antigravity-ide\brain\e59c83ca-7a52-4ae7-aa5a-d42bae1cac03\calibration_plot.png"
plt.savefig(plot_path, dpi=300)
print(f"Plot saved to: {plot_path}")

# Write Calibration Report
report_path = r"C:\Users\stefa\.gemini\antigravity-ide\brain\e59c83ca-7a52-4ae7-aa5a-d42bae1cac03\calibration_report.md"
with open(report_path, "w") as f:
    f.write(f"# Telemetry Voltage Calibration Report\n\n")
    f.write(f"This report documents the linear calibration fit for the battery voltage telemetry reading.\n\n")
    f.write(f"## Calibration Data Table\n\n")
    f.write(f"| Actual Supply Voltage (V) | ESP32 Pin Reading (mV) | Predicted Voltage (V) | Error (V) |\n")
    f.write(f"|--------------------------|------------------------|-----------------------|-----------|\n")
    for act, raw_mv, pred in zip(y, x, y_pred):
        f.write(f"| {act:.2f} | {raw_mv:.1f} | {pred:.3f} | {act - pred:+.3f} |\n")
    f.write(f"\n")
    f.write(f"## Regression Coefficients\n\n")
    f.write(f"*   **Slope (m):** `{m:.6f}`\n")
    f.write(f"*   **Intercept (c):** `{c:.6f}`\n")
    f.write(f"*   **RMSE (Root Mean Square Error):** `{rmse:.6f} V`\n\n")
    f.write(f"## Linear Equation\n\n")
    f.write(f"$$V_{{actual}} = {m:.6f} \\cdot V_{{pin}} + {c:.6f}$$\n\n")
    f.write(f"Where $V_{{pin}}$ is the calibrated voltage read at the ESP32 ADC pin (in Volts).\n\n")
    f.write(f"![Calibration Plot](calibration_plot.png)\n")

print(f"Report saved to: {report_path}")
