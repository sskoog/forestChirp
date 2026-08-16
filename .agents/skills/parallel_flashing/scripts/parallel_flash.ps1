# Reusable helper script for parallel compile, flash, and filesystem uploads
param (
    [hashtable]$nodeMapping = @{
        "node_a" = "COM10";
        "node_b" = "COM11";
        "node_c" = "COM12";
        "node_d" = "COM13";
        "node_e" = "COM14"
    }
)

Write-Host "=== STEP 1: Spawning parallel firmware uploads ==="
$jobs = @()
foreach ($env in $nodeMapping.Keys) {
    $port = $nodeMapping[$env]
    Write-Host "Spawning firmware upload for $env on $port..."
    $proc = Start-Process pio -ArgumentList "run -d firmware/main_all_nodes -e $env -t upload --upload-port $port" -PassThru -NoNewWindow
    $jobs += [PSCustomObject]@{ Env = $env; Port = $port; Process = $proc }
}

Write-Host "Waiting for all firmware uploads to finish..."
foreach ($job in $jobs) {
    $job.Process | Wait-Process
}

Write-Host "Firmware uploads completed. Waiting 4 seconds for native USB CDC ports to re-enumerate..."
Start-Sleep -Seconds 4

Write-Host "=== STEP 2: Spawning parallel LittleFS filesystem uploads ==="
$fsJobs = @()
foreach ($env in $nodeMapping.Keys) {
    $port = $nodeMapping[$env]
    Write-Host "Spawning filesystem upload for $env on $port..."
    $proc = Start-Process pio -ArgumentList "run -d firmware/main_all_nodes -e $env -t uploadfs --upload-port $port" -PassThru -NoNewWindow
    $fsJobs += [PSCustomObject]@{ Env = $env; Port = $port; Process = $proc }
}

Write-Host "Waiting for all filesystem uploads to finish..."
foreach ($fsJob in $fsJobs) {
    $fsJob.Process | Wait-Process
}

Write-Host "=== Parallel Flash & Upload Complete! ==="
