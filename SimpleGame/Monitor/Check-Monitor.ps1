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
Assert-Equal @($state.enemies).Count $state.summary.monstersAlive 'Map living enemy count'
Assert-Equal @($state.enemies | Where-Object { $_.boss }).Count $state.summary.bossesAlive 'Map boss count'
Assert-Equal $state.worldMap.coverage 'simulation-and-loaded' 'World map coverage'
Assert-Equal $state.worldMap.unbounded $true 'Unbounded world flag'
Assert-Equal @($state.worldMap.chunks | Where-Object { $_.loaded }).Count $state.summary.loadedChunks 'Map loaded chunks'
Assert-Equal @($state.enemies.id | Sort-Object -Unique).Count $state.summary.monstersAlive 'Unique enemy actor IDs'
if ($null -eq $state.player.position) { throw 'Missing map player position' }
foreach ($town in $state.towns)
{
    Assert-Equal $town.bounds.width $state.layout.townSizeTiles "Town $($town.id) map width"
    Assert-Equal $town.bounds.height $state.layout.townSizeTiles "Town $($town.id) map height"
    Assert-Equal @($town.mapColor).Count 3 "Town $($town.id) map color"
    $chunks = @($state.worldMap.chunks | Where-Object {
        $_.chunkX -eq $town.position.chunkX -and $_.chunkY -eq $town.position.chunkY
    })
    Assert-Equal $chunks.Count 1 "Town $($town.id) included in map"
}
foreach ($npc in $state.npcs)
{
    $home = @($state.homes | Where-Object { $_.id -eq $npc.houseId -and $_.ownerId -eq $npc.id })
    Assert-Equal $home.Count 1 "NPC $($npc.id) owns a unique home"
    Assert-Equal $home[0].townId $npc.homeTownId "NPC $($npc.id) home district"
}
foreach ($npc in $state.npcs)
{
    Assert-Equal @($npc.weights).Count 4 "NPC $($npc.id) weights"
    Assert-Equal @($npc.relationship).Count 6 "NPC $($npc.id) relationship"
}
if (@($state.recentEvents).Count -gt 100 -or @($state.incidentEvents).Count -gt 100)
{
    throw 'Event window exceeds 100 records'
}
foreach ($event in $state.incidentEvents)
{
    if ($event.category -notin @('killing', 'rumor')) { throw 'Invalid incident category' }
    if ($event.category -eq 'rumor' -and $event.verification -ne 'unverified') { throw 'Rumor treated as fact' }
}

Start-Sleep -Seconds 2
$next = Invoke-RestMethod -Uri $uri -TimeoutSec 5
if ($next.sequence -le $state.sequence -or $next.capturedAtUnixMs -le $state.capturedAtUnixMs)
{
    throw 'Snapshot did not advance. Check if the game is paused in a debugger.'
}
Write-Host 'PASS: Live JSON snapshot advances'
Write-Host 'Monitoring checks completed.'
