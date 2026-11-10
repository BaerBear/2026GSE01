"use strict";

const byId = id => document.getElementById(id);
const format = value => Number(value).toLocaleString("ko-KR", { maximumFractionDigits: 1 });
let snapshot = null;
let selectedNpc = null;
let page = 0;
let lastSignature = "";
let lastChanged = 0;
let townSignature = "";
const pageSize = 50;
let refreshIntervalMs = 2000;
let pollTimer = null;
let polling = false;
const worldMap = new WorldOverview(byId("world-map"), byId("map-status"), byId("map-selection"),
    byId("map-towns"), id =>
    {
        selectedNpc = id;
        renderDetail();
        renderNpcs();
        worldMap.update(snapshot, selectedNpc);
    });

// All server strings are inserted as text, never executable HTML.
function node(tag, text, className)
{
    const element = document.createElement(tag);
    if (text !== undefined)
        element.textContent = text;
    if (className)
        element.className = className;
    return element;
}

function townName(id)
{
    return snapshot.towns.find(town => town.id === id)?.name ?? "야외";
}

function positionText(position)
{
    return "청크 (" + position.chunkX + ", " + position.chunkY + ") / (" +
        format(position.x) + ", " + format(position.y) + ")";
}

function renderSummary()
{
    const data = snapshot.summary;
    const cards = [
        ["생존 NPC", data.npcAlive, "전체 " + format(data.npcTotal) + " · 사망 " + format(data.npcDead)],
        ["생존 몹", data.monstersAlive, "보스 " + format(data.bossesAlive) + " 포함"],
        ["마을", snapshot.towns.length, "현재 로드된 청크 " + format(data.loadedChunks)],
        ["누적 사건", data.eventTotal, "살인 " + format(data.killingsTotal ?? 0) + " · 소문 전달 " + format(data.rumorReportsTotal ?? 0)],
        ["사냥터 자원", snapshot.wildlifeResources.reduce((a, b) => a + b, 0),
            "거점별 " + snapshot.wildlifeResources.map(format).join(" / ")]
    ];
    byId("summary").replaceChildren(...cards.map(([title, value, description]) =>
    {
        const card = node("article", undefined, "metric");
        card.append(node("div", title, "muted"), node("div", format(value), "value"), node("small", description));
        return card;
    }));
    byId("world-time").textContent = "월드 시간 " + format(snapshot.worldTimeSeconds) + "초 · 메시지 #" + snapshot.sequence;
}

function renderTowns()
{
    byId("towns").replaceChildren(...snapshot.towns.map(town =>
    {
        const card = node("article", undefined, "town");
        const title = node("div", undefined, "section-title");
        const townStatus = (town.restored ? "복구됨" : "복구 전") +
            (town.alertEnemyId ? " · 침입 경보" : "");
        title.append(node("h3", town.name), node("span", townStatus, "tag"));
        const stats = node("div", undefined, "stats");
        const values = [
            ["소속 생존 / 사망", format(town.aliveResidents) + " / " + format(town.deadResidents)],
            ["현재 체류 인원", format(town.presentAlive)],
            ["공동 금고", format(town.treasury)],
            ["시장 재고", format(town.stock)],
            ["주민 자산 / 물품", format(town.residentCoins) + " / " + format(town.residentGoods)],
            ["주민 체력 비율", format(town.healthPercent) + "%"]
        ];
        for (const [label, value] of values)
        {
            const stat = node("div", label, "muted");
            stat.append(node("strong", value));
            stats.append(stat);
        }
        card.append(title, node("p", town.themeDescription ?? "", "muted"), stats,
            node("div", "위치 · " + (town.position ? positionText(town.position) : "정보 없음"), "breakdown"),
            node("div", "구호 " + town.relief + " · 평균 깨달음 " + format(town.averageInsight) +
                " · 범죄 합계 " + town.residentCrime + " · 교전 중 " + town.raidingResidents, "breakdown"),
            node("div", "시장 매입 " + town.buyFromNpcPrice + " / 플레이어 구매 " + town.sellToPlayerPrice, "breakdown"),
            node("div", "직업 · " + town.professions.filter(item => item.count).map(item => item.name + " " + item.count).join(" / "), "breakdown"),
            node("div", "행동 · " + town.activities.filter(item => item.count).map(item => item.name + " " + item.count).join(" / "), "breakdown"));
        return card;
    }));
    const signature = JSON.stringify(snapshot.towns.map(town => [town.id, town.name]));
    if (townSignature !== signature)
    {
        const oldValue = byId("town-filter").value;
        const options = [new Option("모든 마을", "")];
        options.push(...snapshot.towns.map(town => new Option(town.name, String(town.id))));
        byId("town-filter").replaceChildren(...options);
        byId("town-filter").value = options.some(option => option.value === oldValue) ? oldValue : "";
        townSignature = signature;
    }
}

function renderNpcs()
{
    if (!snapshot)
        return;
    const query = byId("search").value.trim().toLocaleLowerCase();
    const town = byId("town-filter").value;
    const alive = byId("alive-filter").value;
    const filtered = snapshot.npcs.filter(npc =>
        (town === "" || npc.homeTownId === Number(town)) &&
        (alive === "" || npc.alive === (alive === "alive")) &&
        [npc.id, npc.name, npc.profession, npc.activity].join(" ").toLocaleLowerCase().includes(query));
    const pages = Math.max(1, Math.ceil(filtered.length / pageSize));
    page = Math.max(0, Math.min(page, pages - 1));
    const rows = filtered.slice(page * pageSize, (page + 1) * pageSize).map(npc =>
    {
        const row = node("tr", undefined, npc.alive ? "" : "dead");
        if (npc.id === selectedNpc)
            row.classList.add("selected");
        const name = node("td");
        const button = node("button", "#" + npc.id + " " + npc.name);
        button.addEventListener("click", () =>
        {
            selectedNpc = npc.id;
            renderDetail();
            renderNpcs();
            worldMap.update(snapshot, selectedNpc);
        });
        name.append(button);
        const job = node("td", npc.profession);
        job.append(node("small", npc.ambition));
        const location = node("td", townName(npc.homeTownId));
        location.append(node("small", "현재: " + townName(npc.currentTownId)));
        row.append(name, job, node("td", npc.alive ? npc.activity : "사망"), location,
            node("td", format(npc.health) + " / " + format(npc.maximumHealth)),
            node("td", format(npc.coins)), node("td", format(npc.goods)),
            node("td", format(npc.insight)), node("td", format(npc.crime)),
            node("td", format(npc.weights[1] * 100) + "%"));
        return row;
    });
    if (!rows.length)
    {
        const row = node("tr");
        const cell = node("td", "조건에 맞는 NPC가 없습니다.");
        cell.colSpan = 10;
        row.append(cell);
        rows.push(row);
    }
    byId("npcs").replaceChildren(...rows);
    byId("result-count").textContent = format(filtered.length) + " / " + format(snapshot.npcs.length) + "명 · 50명씩 표시";
    byId("page").textContent = (page + 1) + " / " + pages;
    byId("previous").disabled = page === 0;
    byId("next").disabled = page + 1 >= pages;
}

function renderDetail()
{
    if (!snapshot || selectedNpc === null)
        return;
    const npc = snapshot.npcs.find(value => value.id === selectedNpc);
    if (!npc)
    {
        byId("detail").textContent = "선택한 NPC가 현재 월드에 없습니다.";
        return;
    }
    const target = npc.targetKind === "npc" ? snapshot.npcs.find(value => value.id === npc.targetId) : null;
    const targetText = npc.targetKind === "player" ? "플레이어" :
        npc.targetKind === "monster" ? "몬스터 #" + npc.targetId :
        npc.targetKind === "huntingSite" ? "사냥터 #" + npc.targetId :
        target ? "#" + target.id + " " + target.name : "없음";
    const values = [
        ["주민", "#" + npc.id + " " + npc.name + (npc.alive ? " · 생존" : " · 사망")],
        ["활동 / 목표", npc.activity + " / " + npc.ambition],
        ["현재 위치", positionText(npc.position)],
        ["개인 집", npc.houseId >= 0 ? "주택 #" + (npc.houseId + 1) + " · " + townName(npc.homeTownId) : "없음"],
        ["이주 / 운반", (npc.movingToTownId >= 0 ? townName(npc.movingToTownId) + "로 이주 중" : "이주 계획 없음") +
            (npc.letterId >= 0 ? " · 편지 #" + npc.letterId + " 운반 중" : "")],
        ["알고 있는 마을 소식", (npc.knownNews ?? []).map((id, town) => id >= 0 ? townName(town) + " (#" + id + ")" : null)
            .filter(Boolean).join(" / ") || "전달받은 소식 없음"],
        ["목적지", positionText(npc.destination)],
        ["행동 대상", targetText],
        ["생존 판단", (npc.recovering ? "회복 우선" : "일반 활동") +
            " · 휴식 " + format(npc.restUtility ?? 0) + " / 전투 " + format(npc.fightUtility ?? 0) + " / 도주 " + format(npc.fleeUtility ?? 0)],
        ["배고픔 / 범죄", format(npc.hunger) + " / " + npc.crime],
        ["행동 가중치", ["사냥", "약탈", "거래", "연구"].map((label, i) => label + " " + format(npc.weights[i] * 100) + "%").join(" · ")],
        ["관계", ["신뢰", "두려움", "존경", "원한", "의존", "친밀"].map((label, i) => label + " " + format(npc.relationship[i])).join(" · ")],
        ["전승 / 단서", (npc.heirIndex >= 0 ? "계승자 #" + npc.heirIndex : "초기 주민") + " · 단서 비트 " + npc.clues],
        ["의사결정 횟수", format(npc.decisions)]
    ];
    const list = node("dl");
    for (const [label, value] of values)
        list.append(node("dt", label), node("dd", value));
    byId("detail").replaceChildren(list);
}

function renderEvents()
{
    if (!snapshot)
        return;
    const filter = byId("event-filter").value;
    const query = byId("event-search").value.trim().toLocaleLowerCase();
    const merged = new Map();
    for (const event of [...snapshot.recentEvents, ...(snapshot.incidentEvents ?? [])])
        merged.set(event.id, event);
    const filtered = [...merged.values()].filter(event =>
        (filter === "all" || (filter === "incidents" ? ["killing", "rumor"].includes(event.category) : event.category === filter)) &&
        [event.text, event.actorName, event.subjectName].join(" ").toLocaleLowerCase().includes(query))
        .sort((a, b) => b.id - a.id);
    const events = filtered.map(event =>
    {
        const entry = node("li");
        const category = event.category === "killing" ? "살인·전투 사망 / 확인됨" :
            event.category === "rumor" ? "소문 / 내용 미확인" :
            event.category === "mail" ? "우편" : event.category === "migration" ? "이주" : "일반 사건";
        entry.append(node("strong", "#" + event.id + " · " + category),
            node("div", "[" + format(event.time) + "초] " + event.text));
        if (event.category === "killing" || event.category === "rumor")
            entry.append(node("small", (event.category === "rumor" ? "전달자 → 수신자: " : "가해자 → 피해자: ") +
                event.actorName + " → " + event.subjectName + " · 관련 마을: " + townName(event.townId), "muted"));
        return entry;
    });
    byId("incident-counts").textContent = "누적 살인·전투 사망 " + format(snapshot.summary.killingsTotal ?? 0) +
        "건 · 소문 전달 " + format(snapshot.summary.rumorReportsTotal ?? 0) + "건 · 조회 " + events.length + "건";
    byId("events").replaceChildren(...(events.length ? events : [node("li", "조건에 맞는 사건이 없습니다.", "muted")]));
}

function renderCommunication()
{
    const summary = snapshot.summary;
    byId("communication-counts").textContent = "주택 " + (summary.homesTotal ?? 0) + "채 · 이주 중 " +
        (summary.migrating ?? 0) + "명 · 편지 대기 " + (summary.mailWaiting ?? 0) + " / 운반 " +
        (summary.mailCarried ?? 0) + " / 누적 도착 " + (summary.mailDelivered ?? 0);
    const letters = [...(snapshot.letters ?? [])].sort((a, b) =>
        (a.state >= 2) - (b.state >= 2) || b.id - a.id).slice(0, 50);
    byId("mail-list").replaceChildren(...(letters.length ? letters.map(letter =>
    {
        const carrier = snapshot.npcs.find(npc => npc.id === letter.carrierNpcId);
        return node("li", "편지 #" + letter.id + " · " + townName(letter.fromTownId) + " → " +
            townName(letter.toTownId) + " · " + ["운반자 대기", "운반 중", "도착", "운송 중단"][letter.state] +
            (carrier ? " · " + carrier.name : ""));
    }) : [node("li", "아직 발송된 편지가 없습니다.", "muted")]));
}

async function poll()
{
    if (polling)
        return;
    polling = true;
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 4000);
    try
    {
        const response = await fetch("/state.json", { cache: "no-store", signal: controller.signal });
        if (!response.ok)
            throw new Error("HTTP " + response.status);
        const data = await response.json();
        if (data.schemaVersion !== 1 || data.type !== "world.snapshot" ||
            !Array.isArray(data.npcs) || !Array.isArray(data.towns) || !data.summary)
            throw new Error("지원하지 않는 JSON 메시지입니다.");
        const signature = data.sequence + ":" + data.capturedAtUnixMs;
        if (signature !== lastSignature)
        {
            snapshot = data;
            lastSignature = signature;
            lastChanged = performance.now();
            renderSummary();
            renderTowns();
            renderNpcs();
            renderDetail();
            renderEvents();
            renderCommunication();
            worldMap.update(snapshot, selectedNpc);
            byId("download").disabled = false;
        }
        const stale = performance.now() - lastChanged > 5000 || Date.now() - data.capturedAtUnixMs > 5000;
        byId("connection").textContent = stale ? "데이터 갱신 지연" : "실시간 연결됨 · " + (refreshIntervalMs / 1000) + "초 주기";
        byId("connection").className = stale ? "" : "live";
        byId("updated").textContent = "마지막 상태: " + new Date(data.capturedAtUnixMs).toLocaleString("ko-KR");
        byId("error").hidden = !stale;
        if (stale)
            byId("error").textContent = "게임 상태 갱신이 멈췄습니다. 화면은 마지막 수신 데이터입니다.";
    }
    catch (error)
    {
        byId("connection").textContent = "연결 끊김 · 자동 재연결 중";
        byId("connection").className = "";
        byId("error").hidden = false;
        byId("error").textContent = "게임 실행과 [Monitor] 시작 로그를 확인하세요. " +
            "수신 실패 시 마지막 데이터를 유지합니다. (" + error.message + ")";
    }
    finally
    {
        clearTimeout(timer);
        polling = false;
        pollTimer = setTimeout(poll, refreshIntervalMs);
    }
}

byId("refresh-interval").addEventListener("change", () =>
{
    refreshIntervalMs = Number(byId("refresh-interval").value) === 1000 ? 1000 : 2000;
    clearTimeout(pollTimer);
    if (!polling && location.protocol !== "file:")
        pollTimer = setTimeout(poll, refreshIntervalMs);
});

for (const id of ["search", "town-filter", "alive-filter"])
    byId(id).addEventListener("input", () => { page = 0; renderNpcs(); });
for (const id of ["event-filter", "event-search"])
    byId(id).addEventListener("input", renderEvents);
byId("previous").addEventListener("click", () => { --page; renderNpcs(); });
byId("next").addEventListener("click", () => { ++page; renderNpcs(); });
byId("download").addEventListener("click", () =>
{
    if (!snapshot)
        return;
    const url = URL.createObjectURL(new Blob([JSON.stringify(snapshot, null, 2)], { type: "application/json" }));
    const link = node("a");
    link.href = url;
    link.download = "world-snapshot-" + snapshot.capturedAtUnixMs + ".json";
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
});
if (location.protocol === "file:")
{
    byId("error").hidden = false;
    byId("error").textContent = "파일을 직접 열지 말고, 게임 실행 후 http://127.0.0.1:18765/ 에 접속하세요.";
}
else
    poll();
