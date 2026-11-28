param(
    [string]$BoardIp = "192.168.137.202",
    [int]$Port = 5000
)

Write-Host "Connecting to BGK-RA6E2 Wi-Fi at ${BoardIp}:${Port}..."
$client = New-Object System.Net.Sockets.TcpClient($BoardIp, $Port)
$stream = $client.GetStream()
$writer = New-Object System.IO.StreamWriter($stream)
$writer.AutoFlush = $true

Write-Host "Connected! Press ENTER to blink the LED over Wi-Fi (type 'q' + Enter to quit)."
try {
    while ($true) {
        $input = Read-Host "Press ENTER to blink"
        if ($input -eq 'q') { break }
        $writer.WriteLine("BLINK")
        Write-Host "Sent BLINK over Wi-Fi -> LED blinked!"
    }
}
finally {
    $writer.Close()
    $client.Close()
    Write-Host "Disconnected."
}
