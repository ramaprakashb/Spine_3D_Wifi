/**
 * Spine3DEngine - Custom 3D Articulated Spine & Posture Visualizer (29 Joints)
 * 100% offline, zero external dependencies.
 * Renders 29 anatomical spine joints:
 *   - 5 Sacral/Coccyx (S5-S1)
 *   - 5 Lumbar (L5-L1)        [MPU3]
 *   - 12 Thoracic (T12-T1)    [MPU2]
 *   - 7 Cervical (C7-C1)      [MPU1]
 */
class Spine3DEngine {
    constructor(canvasId) {
        this.canvas = document.getElementById(canvasId);
        this.ctx = this.canvas.getContext('2d');

        // Camera state
        this.yaw = -0.42;
        this.pitch = 0.08;
        this.zoom = 1.0;
        this.dragging = false;
        this.lastX = 0;
        this.lastY = 0;

        // Posture angles (degrees): [Cervical/MPU1, Thoracic/MPU2, Lumbar/MPU3]
        this.angles = {
            cervical: { pitch: 0, roll: 0 },
            thoracic: { pitch: 0, roll: 0 },
            lumbar:   { pitch: 0, roll: 0 }
        };
        this.threshold = 15;
        this.vibrating = false;
        this.time = 0;

        this._bindEvents();
        this._resize();
        window.addEventListener('resize', () => this._resize());
        this._loop();
    }

    _resize() {
        const rect = this.canvas.parentElement.getBoundingClientRect();
        const dpr = window.devicePixelRatio || 1;
        this.width = Math.max(300, rect.width);
        this.height = Math.max(360, rect.height);
        this.canvas.width = Math.round(this.width * dpr);
        this.canvas.height = Math.round(this.height * dpr);
        this.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    }

    _bindEvents() {
        this.canvas.addEventListener('mousedown', (e) => {
            this.dragging = true;
            this.lastX = e.clientX;
            this.lastY = e.clientY;
        });
        window.addEventListener('mouseup', () => { this.dragging = false; });
        window.addEventListener('mousemove', (e) => {
            if (!this.dragging) return;
            const dx = e.clientX - this.lastX;
            const dy = e.clientY - this.lastY;
            this.yaw += dx * 0.008;
            this.pitch = Math.max(-1.1, Math.min(1.1, this.pitch + dy * 0.008));
            this.lastX = e.clientX;
            this.lastY = e.clientY;
        });
        this.canvas.addEventListener('wheel', (e) => {
            e.preventDefault();
            this.zoom = Math.max(0.55, Math.min(2.2, this.zoom - e.deltaY * 0.0008));
        }, { passive: false });
    }

    setView(preset) {
        if (preset === 'side') { this.yaw = -Math.PI / 2; this.pitch = 0.04; }
        else if (preset === 'front') { this.yaw = 0; this.pitch = 0.04; }
        else { this.yaw = -0.42; this.pitch = 0.08; }
    }

    setPosture(cervicalPitch, cervicalRoll, thoracicPitch, thoracicRoll, lumbarPitch, lumbarRoll) {
        this.angles.cervical = { pitch: cervicalPitch, roll: cervicalRoll };
        this.angles.thoracic = { pitch: thoracicPitch, roll: thoracicRoll };
        this.angles.lumbar   = { pitch: lumbarPitch,   roll: lumbarRoll };
    }

    setVibrating(v) {
        this.vibrating = !!v;
    }

    setThreshold(deg) {
        this.threshold = deg;
    }

    _project(p, centerY = 0) {
        const py = p.y - centerY;
        const cy = Math.cos(this.yaw), sy = Math.sin(this.yaw);
        const cp = Math.cos(this.pitch), sp = Math.sin(this.pitch);

        const x1 = p.x * cy - p.z * sy;
        const z1 = p.x * sy + p.z * cy;
        const y2 = py * cp - z1 * sp;
        const z2 = py * sp + z1 * cp;

        const baseSize = Math.min(this.width, this.height);
        const fov = baseSize * 1.15 * this.zoom;
        const dist = 480;
        const scale = fov / (dist + z2);
        return {
            x: this.width * 0.5 + x1 * scale,
            y: this.height * 0.52 - y2 * scale,
            z: z2,
            scale: scale
        };
    }

    _rotPoint(v, rx, rz) {
        const cx = Math.cos(rx), sx = Math.sin(rx);
        const cz = Math.cos(rz), sz = Math.sin(rz);
        const y1 = v.y * cx - v.z * sx;
        const z1 = v.y * sx + v.z * cx;
        const x2 = v.x * cz - y1 * sz;
        const y2 = v.x * sz + y1 * cz;
        return { x: x2, y: y2, z: z1 };
    }

    _segmentColor(devDeg) {
        const abs = Math.abs(devDeg);
        if (abs >= this.threshold) return { fill: '#EF4444', stroke: '#991B1B', glow: 'rgba(239,68,68,0.45)' };
        if (abs >= this.threshold * 0.65) return { fill: '#F59E0B', stroke: '#92400E', glow: 'rgba(245,158,11,0.35)' };
        return { fill: '#B4F105', stroke: '#072F1F', glow: 'rgba(180,241,5,0.35)' };
    }

    _drawFloorGrid(floorY, centerY) {
        const ctx = this.ctx;
        ctx.strokeStyle = 'rgba(255,255,255,0.07)';
        ctx.lineWidth = 1;
        for (let i = -120; i <= 120; i += 30) {
            const a = this._project({ x: i, y: floorY, z: -120 }, centerY);
            const b = this._project({ x: i, y: floorY, z: 120 }, centerY);
            ctx.beginPath(); ctx.moveTo(a.x, a.y); ctx.lineTo(b.x, b.y); ctx.stroke();

            const c = this._project({ x: -120, y: floorY, z: i }, centerY);
            const d = this._project({ x: 120, y: floorY, z: i }, centerY);
            ctx.beginPath(); ctx.moveTo(c.x, c.y); ctx.lineTo(d.x, d.y); ctx.stroke();
        }
    }

    _render() {
        const rect = this.canvas.parentElement.getBoundingClientRect();
        if (Math.abs(rect.width - this.width) > 2 || Math.abs(rect.height - this.height) > 2) {
            this._resize();
        }
        const ctx = this.ctx;
        const w = this.width, h = this.height;
        ctx.clearRect(0, 0, w, h);

        // Dark clinical backdrop matching Spark Admin (#072F1F)
        const grad = ctx.createRadialGradient(w * 0.5, h * 0.45, 30, w * 0.5, h * 0.5, w * 0.72);
        grad.addColorStop(0, '#0E4832');
        grad.addColorStop(1, '#041C12');
        ctx.fillStyle = grad;
        ctx.fillRect(0, 0, w, h);

        // Vibration jitter when vibrator is active
        const vibX = this.vibrating ? Math.sin(this.time * 45) * 3.0 : 0;
        const vibZ = this.vibrating ? Math.cos(this.time * 38) * 3.0 : 0;

        // Build 29 articulated joints from bottom (S5) to top (C1):
        // 0..4   : 5 Sacral (S5..S1)
        // 5..9   : 5 Lumbar (L5..L1)      -> MPU3 at joint 7 (L3)
        // 10..21 : 12 Thoracic (T12..T1) -> MPU2 at joint 15 (T7)
        // 22..28 : 7 Cervical (C7..C1)   -> MPU1 at joint 25 (C4)
        const TOTAL_JOINTS = 29;
        const segments = [];
        let cur = { x: vibX, y: 0, z: vibZ };
        let accPitch = 0;
        let accRoll = 0;

        for (let i = 0; i < TOTAL_JOINTS; i++) {
            let region = 'sacral';
            let segAngle = { pitch: this.angles.lumbar.pitch * 0.35, roll: this.angles.lumbar.roll * 0.35 };
            let radius = 14 + (i / 4) * 3;
            let stepH = 8.5;
            let naturalCurve = -0.025;

            if (i >= 5 && i < 10) {
                region = 'lumbar';
                segAngle = this.angles.lumbar;
                radius = 17.5 - (i - 5) * 0.35;
                stepH = 11.5;
                naturalCurve = -0.045;
            } else if (i >= 10 && i < 22) {
                region = 'thoracic';
                segAngle = this.angles.thoracic;
                radius = 15.8 - (i - 10) * 0.32;
                stepH = 10.0;
                naturalCurve = 0.045;
            } else if (i >= 22) {
                region = 'cervical';
                segAngle = this.angles.cervical;
                radius = 11.5 - (i - 22) * 0.35;
                stepH = 8.8;
                naturalCurve = -0.04;
            }

            const rx = naturalCurve + (segAngle.pitch * Math.PI / 180) * 0.11;
            const rz = (segAngle.roll * Math.PI / 180) * 0.11;

            accPitch += rx;
            accRoll += rz;

            const dir = this._rotPoint({ x: 0, y: stepH, z: 0 }, accPitch, accRoll);
            const next = { x: cur.x + dir.x, y: cur.y + dir.y, z: cur.z + dir.z };

            const spOffset = this._rotPoint({ x: 0, y: -1.5, z: -radius * 1.3 }, accPitch, accRoll);
            const spinous = { x: cur.x + spOffset.x, y: cur.y + spOffset.y, z: cur.z + spOffset.z };

            const lw = this._rotPoint({ x: -radius * 1.35, y: 0, z: -3 }, accPitch, accRoll);
            const rw = this._rotPoint({ x:  radius * 1.35, y: 0, z: -3 }, accPitch, accRoll);

            segments.push({
                idx: i,
                region,
                devDeg: Math.hypot(segAngle.pitch, segAngle.roll),
                pos: { ...cur },
                next: { ...next },
                spinous,
                leftWing: { x: cur.x + lw.x, y: cur.y + lw.y, z: cur.z + lw.z },
                rightWing: { x: cur.x + rw.x, y: cur.y + rw.y, z: cur.z + rw.z },
                radius,
                isMpu: (i === 7 || i === 15 || i === 25),
                mpuLabel: (i === 7) ? 'MPU3 (Lumbar)' : (i === 15) ? 'MPU2 (Thoracic)' : 'MPU1 (Cervical)'
            });

            cur = next;
        }

        // Auto-center the 29-joint spine vertically in the viewport
        const minY = segments[0].pos.y;
        const maxY = segments[segments.length - 1].pos.y;
        const centerY = (minY + maxY) * 0.5;

        this._drawFloorGrid(minY - 14, centerY);

        // Depth-sort segments (far to near)
        const projected = segments.map(s => ({
            ...s,
            p: this._project(s.pos, centerY),
            pSpin: this._project(s.spinous, centerY),
            pL: this._project(s.leftWing, centerY),
            pR: this._project(s.rightWing, centerY)
        })).sort((a, b) => b.p.z - a.p.z);

        // Central spinal cord line
        ctx.lineWidth = 2.5;
        ctx.strokeStyle = 'rgba(180,241,5,0.28)';
        ctx.beginPath();
        segments.forEach((s, idx) => {
            const p = this._project(s.pos, centerY);
            if (idx === 0) ctx.moveTo(p.x, p.y);
            else ctx.lineTo(p.x, p.y);
        });
        ctx.stroke();

        // Draw each of the 29 joints
        for (const s of projected) {
            const col = this._segmentColor(s.devDeg);
            const r = s.radius * s.p.scale;

            // Transverse processes
            ctx.strokeStyle = 'rgba(255,255,255,0.24)';
            ctx.lineWidth = Math.max(1.2, 2.4 * s.p.scale);
            ctx.beginPath();
            ctx.moveTo(s.pL.x, s.pL.y);
            ctx.lineTo(s.pR.x, s.pR.y);
            ctx.stroke();

            // Spinous process
            ctx.strokeStyle = col.fill;
            ctx.lineWidth = Math.max(1.5, 3.2 * s.p.scale);
            ctx.beginPath();
            ctx.moveTo(s.p.x, s.p.y);
            ctx.lineTo(s.pSpin.x, s.pSpin.y);
            ctx.stroke();

            // Vertebral body disc
            ctx.save();
            ctx.shadowColor = col.glow;
            ctx.shadowBlur = 9;
            ctx.fillStyle = col.fill;
            ctx.strokeStyle = col.stroke;
            ctx.lineWidth = 1.3;
            ctx.beginPath();
            ctx.ellipse(s.p.x, s.p.y, r * 1.0, r * 0.48, 0, 0, Math.PI * 2);
            ctx.fill();
            ctx.stroke();
            ctx.restore();

            // MPU sensor node + pill label
            if (s.isMpu) {
                const pulse = 1 + 0.22 * Math.sin(this.time * 5);
                ctx.fillStyle = '#FFFFFF';
                ctx.beginPath();
                ctx.arc(s.pSpin.x, s.pSpin.y, 4.2 * s.p.scale * pulse, 0, Math.PI * 2);
                ctx.fill();

                ctx.font = '600 11px Plus Jakarta Sans, sans-serif';
                const textW = ctx.measureText(s.mpuLabel).width;
                const placeLeft = (s.pSpin.x + textW + 22 > w);
                const lx = placeLeft ? (s.pSpin.x - textW - 18) : (s.pSpin.x + 10);
                const ly = s.pSpin.y - 8;

                ctx.fillStyle = 'rgba(4, 28, 18, 0.85)';
                ctx.fillRect(lx - 4, ly - 3, textW + 10, 18);
                ctx.strokeStyle = 'rgba(180, 241, 5, 0.45)';
                ctx.lineWidth = 1;
                ctx.strokeRect(lx - 4, ly - 3, textW + 10, 18);

                ctx.fillStyle = '#F0FDF4';
                ctx.fillText(s.mpuLabel, lx + 1, ly + 10);
            }
        }

        // Joint count badge in bottom-left
        ctx.fillStyle = 'rgba(255,255,255,0.65)';
        ctx.font = '600 11px Plus Jakarta Sans, sans-serif';
        ctx.fillText('29 Articulated Joints (S5-S1, L5-L1, T12-T1, C7-C1)', 14, h - 12);

        // Vibration alert ring overlay
        if (this.vibrating) {
            ctx.strokeStyle = 'rgba(239, 68, 68, 0.75)';
            ctx.lineWidth = 2;
            const ringR = 24 + Math.sin(this.time * 18) * 6;
            ctx.beginPath();
            ctx.arc(w - 36, 36, ringR * 0.65, 0, Math.PI * 2);
            ctx.stroke();
            ctx.fillStyle = '#FCA5A5';
            ctx.font = '700 11px Plus Jakarta Sans, sans-serif';
            ctx.textAlign = 'right';
            ctx.fillText('VIBRATOR ACTIVE (P104)', w - 62, 40);
            ctx.textAlign = 'left';
        }
    }

    _loop() {
        this.time += 0.016;
        this._render();
        requestAnimationFrame(() => this._loop());
    }
}
