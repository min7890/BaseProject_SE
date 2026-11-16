(() => {
    "use strict";
    const model = globalThis.MonitorModel;
    const get = id => document.getElementById(id);
    const ui = Object.fromEntries([
        "status",
        "updated",
        "notice",
        "scene",
        "live",
        "window",
        "download",
        "file",
        "metrics",
        "villages",
        "kind",
        "search",
        "entities",
        "rows-count",
        "detail",
        "packet"
    ].map(id => [id, get(id)]));
    let snapshot = null;
    let selectedId = null;
    let live = location.protocol !== "file:";
    let timer = null;
    let controller = null;
    let generation = 0;
    let lastChanged = 0;
    let failed = false;
    let importRevision = 0;
    const pollMs = 1000;
    const staleMs = 3500;

    function node(tag, text, className)
    {
        const element = document.createElement(tag);
        if (text !== undefined)
            element.textContent = text;
        if (className)
            element.className = className;
        return element;
    }

    function badge(text, tone)
    {
        return node("span", text, "badge " + tone);
    }

    function connection(text, tone)
    {
        ui.status.textContent = text;
        ui.status.className = "badge " + tone;
    }

    function notice(text, error = false)
    {
        ui.notice.textContent = text;
        ui.notice.className = "notice" + (error ? " error" : "");
    }

    function updateSceneOptions(data)
    {
        const existing = Array.from(ui.scene.options).slice(1);
        if (existing.length === data.scenes.length &&
            existing.every((option, index) => option.value === data.scenes[index].id &&
                                              option.text === data.scenes[index].name))
            return;
        const previous = ui.scene.value;
        ui.scene.replaceChildren(new Option("전체 지역", "all"));
        for (const scene of data.scenes)
            ui.scene.add(new Option(scene.name, scene.id));
        ui.scene.value = data.scenes.some(scene => scene.id === previous) ? previous : "all";
    }

    function renderMetrics()
    {
        const totals = model.totals(snapshot, ui.scene.value);
        const cards = [
            [ "NPC 등록 수", totals.npc_total, "일반 주민 + 주요 퀘스트 NPC" ],
            [ "등장 NPC", totals.npc_present, "활성·생존·등장 상태" ],
            [ "살아 있는 몬스터", totals.monster_alive, "등록 " + totals.monster_total + "마리" ],
            [
                "살아 있는 야생동물",
                totals.wildlife_alive,
                "등록 " + totals.wildlife_total + "마리"
            ],
            [ "마을 수", totals.villages, "야영지는 별도 거점으로 표시" ]
        ];
        ui.metrics.replaceChildren(...cards.map(([ title, count, subtitle ]) => {
            const card = node("article", undefined, "metric");
            card.append(node("p", title), node("strong", String(count)), node("small", subtitle));
            return card;
        }));
    }

    function renderVillages()
    {
        const cards = [];
        for (const scene of model.scenes(snapshot, ui.scene.value))
        {
            for (const village of scene.settlements)
            {
                const card = node("article", undefined, "village");
                const title = node("h3", village.name);
                title.append(badge(scene.paused ? "시뮬레이션 정지" : "진행 중",
                                   scene.paused ? "warn" : "good"));
                card.append(
                    title,
                    node("p",
                         scene.name + " · " + (village.kind === "village" ? "마을" : "거점"),
                         "meta"));
                const details = node("dl");
                for (const [key, value] of [
                         [ "인구", village.population + "명 (등록 주민 기준)" ],
                         [ "분위기", village.mood || "미구현" ],
                         [ "성향", village.disposition || "미구현" ],
                         [
                             "혼란도",
                             village.chaos === undefined ? "기록 없음" : village.chaos + " / 100"
                         ],
                         [
                             "주민 사망",
                             village.resident_deaths === undefined ? "기록 없음"
                                                                   : village.resident_deaths + "명"
                         ],
                         [
                             "주민 피격",
                             village.resident_assaults === undefined
                                 ? "기록 없음"
                                 : village.resident_assaults + "회"
                         ]])
                {
                    details.append(node("dt", key), node("dd", value));
                }
                for (const [key, value] of [[ "마을 금고", village.treasury ],
                                            [ "식량·교역품", village.food ],
                                            [ "누적 거래", village.trades ],
                                            [ "왕래로 도착한 소문", village.rumor_deliveries ]])
                {
                    if (value !== undefined)
                        details.append(node("dt", key), node("dd", String(value)));
                }
                if (village.mood_statistics)
                {
                    const mood = village.mood_statistics;
                    details.append(node("dt", "치안 지수"),
                                   node("dd", mood.security + " / 100"),
                                   node("dt", "경제 지수"),
                                   node("dd", mood.prosperity + " / 100"));
                    for (const [key, label] of [[ "calm", "평온" ],
                                                [ "working", "작업" ],
                                                [ "socializing", "교류" ],
                                                [ "traveling", "이동" ],
                                                [ "fearful", "공포" ],
                                                [ "unobserved", "미확인" ]])
                    {
                        const percent = village.population
                                            ? Math.round(mood[key] * 100 / village.population)
                                            : 0;
                        details.append(node("dt", label),
                                       node("dd", mood[key] + "명 (" + percent + "%)"));
                    }
                    details.append(node("dt", "사망 명부"), node("dd", mood.dead + "명"));
                }
                card.append(details, node("p", "소문", "meta"));
                const rumors = node("ul");
                for (const rumor of village.rumors)
                    rumors.append(node("li", rumor));
                if (!village.rumors.length)
                    rumors.append(node("li", "등록된 소문 없음"));
                card.append(
                    rumors,
                    node(
                        "p",
                        village.state_source === "autonomous_society"
                            ? "자율 사회: 노동·식비·교역·근거리 소문 전파 / 비활성 씬에서도 사회 진행"
                        : village.state_source === "quest_and_player_violence"
                            ? "퀘스트·주민 피해 기준 / 성향은 플레이어에 대한 태도"
                        : village.state_source === "derived_from_quest"
                            ? "분위기·소문: 퀘스트 진행으로 구성 / 성향 시뮬레이션 미구현"
                            : "거점 규칙 기준 / 성향 시뮬레이션 미구현",
                        "source"));
                cards.push(card);
            }
        }
        ui.villages.replaceChildren(
            ...(cards.length ? cards : [ node("p", "등록된 마을·거점이 없습니다.", "empty") ]));
    }

    function health(entity)
    {
        if (entity.health === null)
            return "—";
        return entity.max_health === null ? String(entity.health)
                                          : entity.health + " / " + entity.max_health;
    }

    function coordinate(value)
    {
        return value === null ? "—" : value.toFixed(2);
    }

    function renderEntities()
    {
        const entities = model.entities(snapshot, ui.scene.value, ui.kind.value, ui.search.value);
        ui["rows-count"].textContent = entities.length + "개";
        const rows = entities.map(entity => {
            const row = node("tr", undefined, entity.id === selectedId ? "selected" : "");
            const nameCell = node("td");
            const button = node("button", entity.name, "name");
            button.type = "button";
            button.addEventListener("click", () => {
                selectedId = entity.id;
                renderEntities();
            });
            nameCell.append(button, node("span", entity.id, "id"));
            const stateCell = node("td");
            stateCell.append(
                badge(entity.knocked_back ? "넉백" : entity.state,
                      !entity.alive ? "bad" : (entity.knocked_back ? "warn" : "good")));
            row.append(
                nameCell,
                node("td",
                     entity.scene.settlements.find(v => v.id === entity.settlement_id)?.name ||
                         entity.scene.name),
                node("td", entity.role || "—"),
                node("td", entity.personality || "—"),
                stateCell,
                node("td", health(entity)),
                node("td", entity.coins == null ? "—" : entity.coins + " 닢"),
                node("td",
                     entity.attack_power == null ? "—"
                                                 : entity.attack_power + " / " + entity.defense),
                node("td", entity.destination || "—"),
                node("td", entity.rumors ? entity.rumors.length + "건" : "—"),
                node("td", coordinate(entity.position.x) + ", " + coordinate(entity.position.y)),
                node("td",
                     (entity.active ? "활성" : "비활성") + " / " +
                         (entity.present ? "등장" : "미등장")));
            return row;
        });
        if (!rows.length)
        {
            const cell = node("td", "조건에 맞는 개체가 없습니다.", "empty");
            cell.colSpan = 12;
            const row = node("tr");
            row.append(cell);
            rows.push(row);
        }
        ui.entities.replaceChildren(...rows);
        const selected =
            model.entities(snapshot, "all", "all").find(entity => entity.id === selectedId);
        if (selected)
        {
            const {scene, ...entity} = selected;
            ui.detail.textContent = JSON.stringify({scene_id : scene.id, ...entity}, null, 2);
        }
        else
        {
            ui.detail.textContent = selectedId
                                        ? "선택한 개체가 현재 상태에 없습니다. (맵 재생성·제거)"
                                        : "개체 이름을 선택하세요.";
        }
    }

    function render()
    {
        if (!snapshot)
            return;
        renderMetrics();
        renderVillages();
        renderEntities();
        ui.packet.textContent =
            "schema 1 · #" + snapshot.sequence + " · " +
            new TextEncoder().encode(JSON.stringify(snapshot)).length.toLocaleString() + " bytes";
        ui.updated.textContent =
            new Date(snapshot.generated_at_ms).toLocaleTimeString("ko-KR") + " 수집 · 활성 지역: " +
            (snapshot.scenes.find(scene => scene.id === snapshot.active_scene)?.name ||
             snapshot.active_scene);
        ui.download.disabled = false;
    }

    function accept(data, imported = false)
    {
        const valid = model.validate(data);
        if (!imported && snapshot && valid.session === snapshot.session &&
            valid.sequence < snapshot.sequence)
            return;
        const changed =
            !snapshot || valid.session !== snapshot.session || valid.sequence !== snapshot.sequence;
        if (changed || imported)
            lastChanged = performance.now();
        snapshot = valid;
        updateSceneOptions(valid);
        failed = false;
        render();
        if (imported)
        {
            connection("JSON 파일 · 오프라인", "warn");
            notice("불러온 파일의 상태입니다. 실시간 연결을 누르면 게임 상태 수신을 재개합니다.");
        }
    }

    async function poll()
    {
        const revision = generation;
        controller = new AbortController();
        const currentController = controller;
        const timeout = setTimeout(() => currentController.abort(), 2000);
        try
        {
            const response =
                await fetch("/api/state", {cache : "no-store", signal : currentController.signal});
            if (!response.ok)
                throw new Error("HTTP " + response.status);
            const data = await response.json();
            if (!live || revision !== generation)
                return;
            if (data?.type === "waiting")
            {
                connection("게임 상태 대기", "warn");
                notice("서버 연결 완료. 첫 상태 수집을 기다립니다.");
            }
            else
            {
                accept(data);
                const stale = performance.now() - lastChanged > staleMs;
                document.body.classList.toggle("stale", stale);
                connection(stale ? "상태 갱신 지연" : "실시간 연결", stale ? "warn" : "good");
                notice(
                    stale
                        ? "같은 순번이 계속 수신됩니다. 게임 업데이트가 멈췄는지 확인하세요."
                        : "읽기 전용 JSON 수신 중 · 비활성 씬의 개체는 마지막 시뮬레이션 상태입니다.");
            }
        }
        catch (error)
        {
            if (!live || revision !== generation)
                return;
            failed = true;
            document.body.classList.add("stale");
            connection("연결 끊김", "bad");
            notice("게임 또는 모니터 서버를 확인하세요. 마지막 수신 상태를 유지합니다. " +
                       error.message,
                   true);
        }
        finally
        {
            clearTimeout(timeout);
            if (controller === currentController)
                controller = null;
            if (live && revision === generation)
                timer = setTimeout(poll, pollMs);
        }
    }

    function stopLive()
    {
        live = false;
        ++generation;
        clearTimeout(timer);
        if (controller)
            controller.abort();
        document.body.classList.remove("stale");
    }

    ui.live.addEventListener("click", () => {
        if (location.protocol === "file:")
        {
            notice("실시간 연결은 게임이 제공하는 http://127.0.0.1:8765/ 페이지에서 사용하세요.",
                   true);
            return;
        }
        ++importRevision;
        stopLive();
        snapshot = null;
        selectedId = null;
        failed = false;
        ui.download.disabled = true;
        live = true;
        connection("연결 중", "warn");
        poll();
    });
    ui.window.addEventListener("click",
                               () => window.open(location.href,
                                                 "greyhaven-monitor-" + Date.now(),
                                                 "popup,width=1400,height=900"));
    ui.download.addEventListener("click", () => {
        if (!snapshot)
            return;
        const url = URL.createObjectURL(
            new Blob([ JSON.stringify(snapshot, null, 2) ], {type : "application/json"}));
        const link = node("a");
        link.href = url;
        link.download = "world-state-" + snapshot.sequence + ".json";
        link.click();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
    });
    ui.file.addEventListener("change", async () => {
        const file = ui.file.files[0];
        if (!file)
            return;
        const revision = ++importRevision;
        if (file.size > 5 * 1024 * 1024)
        {
            notice("JSON 파일은 5MB 이하로 선택하세요.", true);
            ui.file.value = "";
            return;
        }
        try
        {
            const data = model.validate(JSON.parse(await file.text()));
            if (revision !== importRevision)
                return;
            stopLive();
            selectedId = null;
            accept(data, true);
        }
        catch (error)
        {
            notice("JSON을 불러오지 못했습니다: " + error.message, true);
        }
        finally
        {
            ui.file.value = "";
        }
    });
    for (const control of [ui.scene, ui.kind, ui.search])
        control.addEventListener("input", render);
    window.addEventListener("beforeunload", stopLive);
    setInterval(() => {
        if (!live || !snapshot || failed)
            return;
        if (performance.now() - lastChanged > staleMs)
        {
            document.body.classList.add("stale");
            connection("상태 갱신 지연", "warn");
        }
    }, 500);
    if (live)
        poll();
    else
        notice(
            "파일 보기 모드입니다. JSON 불러오기로 저장된 상태를 확인하거나 게임의 로컬 주소를 여세요.");
})();
