"use strict";

// One redraw per snapshot (or resize), no frame loop and no extra HTTP requests.
class WorldOverview
{
    constructor(canvas, status, selection, townList, selectNpc)
    {
        this.canvas = canvas;
        this.status = status;
        this.selection = selection;
        this.townList = townList;
        this.selectNpc = selectNpc;
        this.data = null;
        this.hits = [];
        this.selected = null;
        this.resize = new ResizeObserver(() => this.draw());
        this.resize.observe(canvas);
        canvas.addEventListener("pointermove", event => this.hover(event));
        canvas.addEventListener("pointerleave", () => this.resetHover());
        canvas.addEventListener("click", event =>
        {
            const hit = this.pick(event);
            if (hit?.kind === "npc")
                this.selectNpc(hit.id);
        });
    }

    update(data, selected)
    {
        this.data = data;
        this.selected = selected;
        this.resetHover();
        this.draw();
    }

    static local(position, anchor, size)
    {
        // Subtract chunk indices first to keep nearby float precision far from spawn.
        return [(position.chunkX - anchor.chunkX) * size + position.x,
            (position.chunkY - anchor.chunkY) * size + position.y];
    }

    static iso(x, y)
    {
        return [x - y, (x + y) * .5];
    }

    static corners(x, y, width, height)
    {
        return [[x, y], [x + width, y], [x + width, y + height], [x, y + height]];
    }

    draw()
    {
        const data = this.data;
        if (!data)
            return;
        this.hits = [];
        const ctx = this.canvas.getContext("2d");
        if (!ctx)
        {
            this.status.textContent = "이 브라우저에서는 Canvas 지도를 사용할 수 없습니다.";
            return;
        }
        const width = this.canvas.clientWidth;
        const height = this.canvas.clientHeight;
        if (width < 1 || height < 1)
            return;
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        this.canvas.width = Math.round(width * ratio);
        this.canvas.height = Math.round(height * ratio);
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        ctx.fillStyle = "#0e1715";
        ctx.fillRect(0, 0, width, height);
        if (!data.worldMap || !data.player || !Array.isArray(data.enemies))
        {
            this.status.textContent = "지도 JSON이 없습니다. 게임을 새로 빌드하고 재실행해 주세요.";
            this.townList.replaceChildren();
            return;
        }

        const size = data.layout.chunkSize;
        const anchor = data.player.position;
        const local = position => WorldOverview.local(position, anchor, size);
        const chunks = data.worldMap.chunks.map(chunk => ({ ...chunk,
            x: (chunk.chunkX - anchor.chunkX) * size,
            y: (chunk.chunkY - anchor.chunkY) * size }));
        const towns = data.towns.map(town => ({ ...town, origin: local(town.bounds.origin),
            color: "rgb(" + town.mapColor.join(",") + ")" }));
        const npcs = data.npcs.filter(npc => npc.alive);
        const points = chunks.flatMap(chunk => WorldOverview.corners(chunk.x, chunk.y, size, size));
        for (const town of towns)
            points.push(...WorldOverview.corners(...town.origin, town.bounds.width, town.bounds.height));
        for (const actor of [...npcs, ...data.enemies, data.player])
            points.push(local(actor.position));
        let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
        for (const [x, y] of points)
        {
            const [px, py] = WorldOverview.iso(x, y);
            minX = Math.min(minX, px);
            maxX = Math.max(maxX, px);
            minY = Math.min(minY, py);
            maxY = Math.max(maxY, py);
        }
        // Reserve room for labels at all four map edges.
        const marginX = Math.min(115, width * .22);
        const marginY = 55;
        const scale = Math.min((width - marginX * 2) / Math.max(1, maxX - minX),
            (height - marginY * 2) / Math.max(1, maxY - minY));
        const project = (x, y) =>
        {
            const [px, py] = WorldOverview.iso(x, y);
            return [width / 2 + (px - (minX + maxX) / 2) * scale,
                height / 2 + (py - (minY + maxY) / 2) * scale];
        };
        const polygon = (points, fill, stroke, lineWidth = 1) =>
        {
            ctx.beginPath();
            points.map(([x, y]) => project(x, y)).forEach(([x, y], i) =>
                i ? ctx.lineTo(x, y) : ctx.moveTo(x, y));
            ctx.closePath();
            if (fill)
            {
                ctx.fillStyle = fill;
                ctx.fill();
            }
            if (stroke)
            {
                ctx.strokeStyle = stroke;
                ctx.lineWidth = lineWidth;
                ctx.stroke();
            }
        };
        for (const chunk of chunks)
        {
            polygon(WorldOverview.corners(chunk.x, chunk.y, size, size),
                chunk.loaded ? "#243b31" : "#182820", "#3a5044");
            // Crossing roads are the same central two tiles as the game world.
            const road = size / 2 - 1;
            polygon(WorldOverview.corners(chunk.x + road, chunk.y, 2, size), "#65705a55");
            polygon(WorldOverview.corners(chunk.x, chunk.y + road, size, 2), "#65705a55");
        }
        for (const town of towns)
        {
            ctx.globalAlpha = .18;
            polygon(WorldOverview.corners(...town.origin, town.bounds.width, town.bounds.height), town.color);
            ctx.globalAlpha = 1;
            polygon(WorldOverview.corners(...town.origin, town.bounds.width, town.bounds.height), null, town.color, 2);
        }
        for (const town of towns)
            for (const other of towns)
            {
                if (other.id <= town.id)
                    continue;
                const [x, y] = local(town.position), [ox, oy] = local(other.position);
                const pitch = data.layout.townSizeTiles + data.layout.townGapTiles;
                if (Math.abs(Math.hypot(ox - x, oy - y) - pitch) < 1 && (x === ox || y === oy))
                    polygon(WorldOverview.corners(x, y, ox - x || 2, oy - y || 2), "#c6b99055");
            }
        for (const home of data.homes ?? [])
        {
            const [x, y] = local(home.position);
            polygon(WorldOverview.corners(x - .6, y - .6, 1.2, 1.2),
                home.ownerId >= 0 ? "#d9cfb4" : "#7b8b7b");
        }
        // Labels use their own band above the village center; dots stay on the ground.
        ctx.font = '12px "Malgun Gothic", sans-serif';
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        for (const town of towns)
        {
            const [x, y] = project(...local(town.position));
            const title = (town.id + 1) + ". " + town.name;
            const labelWidth = Math.min(ctx.measureText(title).width + 14, width - 8);
            const labelX = Math.max(labelWidth / 2 + 4, Math.min(width - labelWidth / 2 - 4, x));
            const labelY = Math.max(16, y - Math.min(35, size * scale * .45));
            ctx.fillStyle = "#0d1816ed";
            ctx.fillRect(labelX - labelWidth / 2, labelY - 11, labelWidth, 22);
            ctx.fillStyle = town.color;
            ctx.fillText(title, labelX, labelY, labelWidth - 10);
        }
        const dot = (actor, kind, color, radius, text) =>
        {
            const [x, y] = project(...local(actor.position));
            ctx.beginPath();
            ctx.arc(x, y, radius, 0, Math.PI * 2);
            ctx.fillStyle = color;
            ctx.fill();
            ctx.strokeStyle = "#08120e";
            ctx.lineWidth = 1;
            ctx.stroke();
            if (kind === "npc" && actor.id === this.selected)
            {
                ctx.beginPath();
                ctx.arc(x, y, radius + 4, 0, Math.PI * 2);
                ctx.strokeStyle = "#ffffff";
                ctx.stroke();
            }
            const pos = actor.position;
            this.hits.push({ x, y, kind, id: actor.id,
                text: text + " · 청크 (" + pos.chunkX + ", " + pos.chunkY + ") / (" +
                    pos.x.toFixed(1) + ", " + pos.y.toFixed(1) + ")" });
        };
        for (const npc of npcs)
            dot(npc, "npc", "#80d8c0", 3.5, "NPC #" + npc.id + " " + npc.name + " · " + npc.activity);
        for (const enemy of data.enemies)
        {
            const color = enemy.boss ? "#eaa2ff"
                : enemy.rank === 2 ? "#f1cf5f"
                : enemy.rank === 1 ? "#6faaff" : "#ff867e";
            dot(enemy, "enemy", color, enemy.boss || enemy.rank > 0 ? 6 : 4,
                (enemy.rank > 0 ? enemy.rankName + " " + enemy.affix + " · " : "") +
                (enemy.name ?? (enemy.boss ? "보스" : "적")) + (enemy.ranged ? " · 원거리" : "") +
                " #" + enemy.id + " · HP " + Math.ceil(enemy.health) +
                " · " + ({ patrol: "순찰", chase: "추적", windup: "공격 준비", return: "복귀", recover: "빈틈" }[enemy.behavior] ?? "대기") +
                (enemy.targetKind === "npc" ? " → NPC #" + enemy.targetNpcId : enemy.targetKind === "player" ? " → 플레이어" : ""));
        }
        dot(data.player, "player", "#ffe69d", 5, "플레이어 · HP " + Math.ceil(data.player.health));
        this.status.textContent = "자동 전체 맞춤 · 마을 " + towns.length + "개 · 생존 NPC " + npcs.length +
            "명 · 적 " + data.enemies.length + "개(보스 포함) · 표시 청크 " + chunks.length + "개 · 메시지 #" + data.sequence;
        this.canvas.setAttribute("aria-label", "쿼터뷰 월드 지도. " + this.status.textContent);
        this.townList.replaceChildren(...towns.map(town =>
        {
            const item = document.createElement("span");
            const origin = town.bounds.origin;
            item.textContent = (town.id + 1) + ". " + town.name + " · 청크 (" + origin.chunkX + ", " + origin.chunkY +
                ") · " + town.bounds.width + "×" + town.bounds.height + "타일";
            return item;
        }));
    }

    pick(event)
    {
        const bounds = this.canvas.getBoundingClientRect();
        const x = event.clientX - bounds.left, y = event.clientY - bounds.top;
        let nearest = null, distance = 10;
        for (const hit of this.hits)
        {
            const current = Math.hypot(hit.x - x, hit.y - y);
            if (current < distance)
            {
                distance = current;
                nearest = hit;
            }
        }
        return nearest;
    }

    hover(event)
    {
        const hit = this.pick(event);
        this.selection.textContent = hit?.text ?? "점 위에 마우스를 올리면 이름과 현재 위치가 표시됩니다.";
        this.canvas.style.cursor = hit?.kind === "npc" ? "pointer" : "default";
    }

    resetHover()
    {
        this.selection.textContent = "NPC 점을 클릭하면 아래 상세 정보와 연결됩니다. 이동 위치는 새 상태를 수신할 때 갱신됩니다.";
        this.canvas.style.cursor = "default";
    }
}
