let spine3d = null;
let trendChart = null;
const historySeries = { c: [], t: [], l: [] };

document.addEventListener('DOMContentLoaded', () => {
    // Sidebar toggles (matching Spark Admin)
    const sidebar = document.getElementById('sidebar');
    const toggleBtn = document.getElementById('sidebar-toggle');
    const desktopToggle = document.getElementById('desktop-sidebar-toggle');
    if (toggleBtn && sidebar) {
        toggleBtn.addEventListener('click', () => sidebar.classList.toggle('show'));
    }
    if (desktopToggle && sidebar) {
        desktopToggle.addEventListener('click', () => document.body.classList.toggle('sidebar-collapsed'));
    }

    // Initialize 3D Spine Engine
    spine3d = new Spine3DEngine('spine-3d-canvas');

    // Initialize ApexCharts Trend Chart
    const chartEl = document.getElementById('posture-trend-chart');
    if (chartEl && typeof ApexCharts !== 'undefined') {
        trendChart = new ApexCharts(chartEl, {
            chart: { type: 'line', height: 155, toolbar: { show: false }, animations: { enabled: false } },
            series: [
                { name: 'Cervical', data: [] },
                { name: 'Thoracic', data: [] },
                { name: 'Lumbar', data: [] }
            ],
            colors: ['#072F1F', '#B4F105', '#F59E0B'],
            stroke: { width: 2, curve: 'smooth' },
            xaxis: { labels: { show: false } },
            yaxis: { min: -20, max: 45 },
            legend: { position: 'bottom', fontSize: '11px' },
            grid: { borderColor: '#E9EFEF', strokeDashArray: 4 }
        });
        trendChart.render();
    }

    // Vibrator Buttons
    const triggerVib = async (mode) => {
        const res = await fetch('/api/vibrator', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ mode })
        });
        const data = await res.json();
        const badge = document.getElementById('vib-link-status');
        if (data.ok) {
            badge.textContent = `Sent ${data.cmd} over Wi-Fi`;
            badge.className = 'stat-value fs-5 mt-1 text-success';
        } else {
            badge.textContent = 'Wi-Fi Timeout (Check Hotspot)';
            badge.className = 'stat-value fs-5 mt-1 text-danger';
        }
    };

    document.getElementById('btn-vib-pulse').addEventListener('click', () => triggerVib('pulse'));
    document.getElementById('btn-pulse-top').addEventListener('click', () => triggerVib('pulse'));
    document.getElementById('sidebar-btn-vib').addEventListener('click', (e) => { e.preventDefault(); triggerVib('pulse'); });
    document.getElementById('btn-banner-vibrate').addEventListener('click', (e) => { e.preventDefault(); triggerVib('pulse'); });
    document.getElementById('btn-vib-on').addEventListener('click', () => triggerVib('on'));
    document.getElementById('btn-vib-off').addEventListener('click', () => triggerVib('off'));

    // Enter key in browser also pulses vibrator over Wi-Fi!
    window.addEventListener('keydown', (e) => {
        if (e.key === 'Enter') triggerVib('pulse');
    });

    // Calibrate button
    const doCalibrate = async () => {
        await fetch('/api/calibrate', { method: 'POST' });
        ['sim-mpu1', 'sim-mpu2', 'sim-mpu3'].forEach(id => { document.getElementById(id).value = 0; });
        ['lbl-mpu1', 'lbl-mpu2', 'lbl-mpu3'].forEach(id => { document.getElementById(id).textContent = '0°'; });
    };
    document.getElementById('btn-calibrate').addEventListener('click', doCalibrate);
    document.getElementById('sidebar-btn-cal').addEventListener('click', (e) => { e.preventDefault(); doCalibrate(); });

    // Threshold slider
    const threshSlider = document.getElementById('thresh-slider');
    threshSlider.addEventListener('input', async () => {
        const val = parseInt(threshSlider.value, 10);
        document.getElementById('thresh-val').textContent = `${val}°`;
        document.getElementById('alert-sub-text').textContent = `Threshold: ${val}°`;
        spine3d.setThreshold(val);
        await fetch('/api/threshold', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ threshold: val })
        });
    });

    // Slouch simulator sliders
    const simToggle = document.getElementById('sim-mode-toggle');
    const pushSim = async () => {
        const a1 = parseFloat(document.getElementById('sim-mpu1').value);
        const a2 = parseFloat(document.getElementById('sim-mpu2').value);
        const a3 = parseFloat(document.getElementById('sim-mpu3').value);
        document.getElementById('lbl-mpu1').textContent = `${a1}°`;
        document.getElementById('lbl-mpu2').textContent = `${a2}°`;
        document.getElementById('lbl-mpu3').textContent = `${a3}°`;
        await fetch('/api/simulate', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ sim_mode: simToggle.checked, angles: [a1, a2, a3] })
        });
    };
    ['sim-mpu1', 'sim-mpu2', 'sim-mpu3'].forEach(id => {
        document.getElementById(id).addEventListener('input', pushSim);
    });
    simToggle.addEventListener('change', pushSim);

    // Poll live status every 350ms
    const pollStatus = async () => {
        try {
            const res = await fetch('/api/status');
            const st = await res.json();

            document.getElementById('sidebar-ip-label').textContent = `${st.board_ip}:${st.tcp_port}`;
            document.getElementById('header-port-badge').textContent = `TCP ${st.board_ip}:${st.tcp_port}`;

            const [p1, p2, p3] = st.pitch;
            const [r1, r2, r3] = st.roll;
            spine3d.setPosture(p1, r1, p2, r2, p3, r3);
            spine3d.setVibrating(st.vibrator_on);
            spine3d.setThreshold(st.threshold_deg);

            document.getElementById('stat-slouch-deg').textContent = `${st.slouch_deg}°`;
            document.getElementById('tbl-mpu1-pitch').textContent = `${p1.toFixed(1)}°`;
            document.getElementById('tbl-mpu2-pitch').textContent = `${p2.toFixed(1)}°`;
            document.getElementById('tbl-mpu3-pitch').textContent = `${p3.toFixed(1)}°`;

            for (let i = 0; i < 3; i++) {
                const cell = document.getElementById(`tbl-mpu${i + 1}-st`);
                if (st.mpu_ok[i]) {
                    cell.innerHTML = '<span class="sensor-dot dot-ok"></span>Live I2C';
                } else {
                    cell.innerHTML = '<span class="sensor-dot dot-sim"></span>Sim';
                }
            }

            const banner = document.getElementById('alert-banner-card');
            const badgeText = document.getElementById('alert-badge-text');
            const mainText = document.getElementById('alert-main-text');
            const trendBadge = document.getElementById('stat-slouch-badge');
            const vibBadge = document.getElementById('vib-state-badge');

            if (st.alert_active) {
                banner.classList.add('slouch-danger');
                badgeText.textContent = 'SLOUCH ALERT!';
                mainText.textContent = `Excessive slouch (${st.slouch_deg}°) — Vibrator actuated!`;
                trendBadge.className = 'trend-badge trend-down';
                trendBadge.innerHTML = '<i class="bi bi-exclamation-triangle"></i><span>Slouching Detected</span>';
            } else {
                banner.classList.remove('slouch-danger');
                badgeText.textContent = 'Posture OK';
                mainText.textContent = 'Spine alignment is within safe ergonomic range';
                trendBadge.className = 'trend-badge trend-up';
                trendBadge.innerHTML = '<i class="bi bi-check-circle"></i><span>Optimal Upright Alignment</span>';
            }

            vibBadge.textContent = st.vibrator_on ? 'VIBRATING' : 'IDLE';
            vibBadge.className = st.vibrator_on ? 'badge bg-danger' : 'badge bg-secondary';

            if (trendChart) {
                historySeries.c.push(p1); if (historySeries.c.length > 20) historySeries.c.shift();
                historySeries.t.push(p2); if (historySeries.t.length > 20) historySeries.t.shift();
                historySeries.l.push(p3); if (historySeries.l.length > 20) historySeries.l.shift();
                trendChart.updateSeries([
                    { data: historySeries.c },
                    { data: historySeries.t },
                    { data: historySeries.l }
                ]);
            }
        } catch (err) {
            // ignore transient poll error
        }
    };

    setInterval(pollStatus, 350);
    pollStatus();
});
