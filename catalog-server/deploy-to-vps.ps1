param(
  [string]$VpsHost = "84.201.171.228",
  [string]$VpsUser = "ubuntu",
  [string]$RemoteDir = "/opt/willwixgram-catalog",
  [int]$Port = 4789,
  [string]$ProxyScript = "D:\telegramdst\tools\ssh_proxy.py",
  [switch]$NoProxy
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path

Write-Host "[1/4] Rebuilding catalog.json and SHA-256 checksums..."
node (Join-Path $scriptDir "build-catalog.mjs")
if ($LASTEXITCODE -ne 0) { throw "build-catalog.mjs failed" }

$distDir = Join-Path $scriptDir "dist"
$serverJs = Join-Path $scriptDir "server.mjs"
$sshOpts = @("-o", "StrictHostKeyChecking=no")
if (-not $NoProxy -and (Test-Path $ProxyScript)) {
  $sshOpts += @("-o", "ProxyCommand=python $ProxyScript %h %p")
}

Write-Host "[2/4] Preparing $RemoteDir on $VpsUser@$VpsHost..."
& ssh @sshOpts "$VpsUser@$VpsHost" "sudo mkdir -p $RemoteDir/dist && sudo chown -R ${VpsUser}:${VpsUser} $RemoteDir"
if ($LASTEXITCODE -ne 0) { throw "SSH mkdir failed" }

Write-Host "[3/4] Uploading server.mjs, catalog.json and plugins..."
& scp @sshOpts $serverJs "${VpsUser}@${VpsHost}:${RemoteDir}/server.mjs"
if ($LASTEXITCODE -ne 0) { throw "SCP server.mjs failed" }
& scp @sshOpts "$distDir\*" "${VpsUser}@${VpsHost}:${RemoteDir}/dist/"
if ($LASTEXITCODE -ne 0) { throw "SCP dist files failed" }

Write-Host "[4/4] Restarting willwixgram-catalog systemd service on port $Port..."
$unitCmd = @"
sudo tee /etc/systemd/system/willwixgram-catalog.service > /dev/null <<'EOF'
[Unit]
Description=Willwixgram Plugin Catalog HTTP Server
After=network.target

[Service]
Type=simple
User=$VpsUser
WorkingDirectory=$RemoteDir
Environment=HOST=0.0.0.0
Environment=PORT=$Port
ExecStart=/usr/bin/node $RemoteDir/server.mjs
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
EOF
sudo systemctl daemon-reload
sudo systemctl enable --now willwixgram-catalog
sudo systemctl restart willwixgram-catalog
sudo systemctl is-active willwixgram-catalog
"@
& ssh @sshOpts "$VpsUser@$VpsHost" $unitCmd
if ($LASTEXITCODE -ne 0) { throw "systemd setup failed" }

Write-Host "Done! Standalone Catalog URL: http://${VpsHost}:${Port}/catalog.json"
