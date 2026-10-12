param(
    [string]$BaseUrl = 'http://127.0.0.1:18765'
)

$ErrorActionPreference = 'Stop'

function Assert-Equal($Actual, $Expected, [string]$Label)
{
    if ($Actual -ne $Expected)
    {
        throw "$Label : actual=$Actual expected=$Expected"
    }
    Write-Host "PASS: $Label"
}

# Read-only checks against a running game. No save files or NPC state are changed.
$uri = $BaseUrl.TrimEnd('/') + '/state.json'
$state = Invoke-RestMethod -Uri $uri -TimeoutSec 5
Assert-Equal $state.schemaVersion 1 'JSON schema version'
Assert-Equal $state.type 'world.snapshot' 'Message type'
Assert-Equal @($state.npcs).Count $state.summary.npcTotal 'NPC total'
$living = @($state.npcs | Where-Object { $_.alive })
Assert-Equal $living.Count $state.summary.npcAlive 'Living NPC count'
Assert-Equal ($state.summary.npcTotal - $living.Count) $state.summary.npcDead 'Dead NPC count'
Assert-Equal @($state.npcs.id | Sort-Object -Unique).Count $state.summary.npcTotal 'Unique NPC IDs'

foreach ($town in $state.towns)
{
    $residents = @($state.npcs | Where-Object { $_.homeTownId -eq $town.id })
    $aliveResidents = @($residents | Where-Object { $_.alive })
    $present = @($living | Where-Object { $_.currentTownId -eq $town.id })
    Assert-Equal $residents.Count $town.residents "Town $($town.id) residents"
    Assert-Equal $aliveResidents.Count $town.aliveResidents "Town $($town.id) alive residents"
    Assert-Equal ($residents.Count - $aliveResidents.Count) $town.deadResidents "Town $($town.id) dead residents"
    Assert-Equal $present.Count $town.presentAlive "Town $($town.id) present count"
    $coins = 0L
    $goods = 0L
    foreach ($npc in $aliveResidents)
    {
        $coins += $npc.coins
        $goods += $npc.goods
    }
    Assert-Equal $coins $town.residentCoins "Town $($town.id) resident money"
    Assert-Equal $goods $town.residentGoods "Town $($town.id) resident goods"
}

if ($state.summary.bossesAlive -gt $state.summary.monstersAlive)
{
    throw 'Boss count exceeds total living monsters'
}
foreach ($npc in $state.npcs)
{
    Assert-Equal @($npc.weights).Count 4 "NPC $($npc.id) weights"
    Assert-Equal @($npc.relationship).Count 6 "NPC $($npc.id) relationship"
}
if (@($state.recentEvents).Count -gt 20)
{
    throw 'More than 20 recent events received'
}

Start-Sleep -Seconds 2
$next = Invoke-RestMethod -Uri $uri -TimeoutSec 5
if ($next.sequence -le $state.sequence -or $next.capturedAtUnixMs -le $state.capturedAtUnixMs)
{
    throw 'Snapshot did not advance. Check if the game is paused in a debugger.'
}
Write-Host 'PASS: Live JSON snapshot advances'
Write-Host 'Monitoring checks completed.'
