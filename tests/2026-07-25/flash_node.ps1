param (
    [string]$env,
    [string]$port
)

Write-Host "Starting compilation and flashing for $env on $port..."
pio run -e $env -t upload --upload-port $port

Write-Host "Flashing completed. Waiting 4 seconds for port to re-enumerate..."
Start-Sleep -Seconds 4

Write-Host "Uploading LittleFS filesystem to $env on $port..."
pio run -e $env -t uploadfs --upload-port $port

Write-Host "All operations completed for $env."
