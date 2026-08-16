# Telemetry Voltage Calibration Report

This report documents the linear calibration fit for the battery voltage telemetry reading.

## Calibration Data Table

| Actual Supply Voltage (V) | ESP32 Pin Reading (mV) | Predicted Voltage (V) | Error (V) |
|--------------------------|------------------------|-----------------------|-----------|
| 6.00 | 988.0 | 5.998 | +0.002 |
| 7.00 | 1166.0 | 7.006 | -0.006 |
| 9.00 | 1517.0 | 8.994 | +0.006 |
| 11.00 | 1872.0 | 11.004 | -0.004 |
| 12.00 | 2046.0 | 11.989 | +0.011 |
| 13.00 | 2227.0 | 13.014 | -0.014 |
| 14.00 | 2400.0 | 13.994 | +0.006 |

## Regression Coefficients

*   **Slope (m):** `5.663030`
*   **Intercept (c):** `0.402918`
*   **RMSE (Root Mean Square Error):** `0.008023 V`

## Linear Equation

$$V_{actual} = 5.663030 \cdot V_{pin} + 0.402918$$

Where $V_{pin}$ is the calibrated voltage read at the ESP32 ADC pin (in Volts).

![Calibration Plot](calibration_plot.png)
