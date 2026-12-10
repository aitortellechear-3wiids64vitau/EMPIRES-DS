class RetroAudioEngine {
  private ctx: AudioContext | null = null;
  public muted = false;
  private lastSoundTime: Record<string, number> = {};

  private ensureContext(): AudioContext | null {
    if (this.muted) return null;
    if (!this.ctx && typeof window !== 'undefined') {
      const AudioCtx = window.AudioContext || (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
      if (AudioCtx) {
        this.ctx = new AudioCtx();
      }
    }
    if (this.ctx && this.ctx.state === 'suspended') {
      this.ctx.resume().catch(() => {});
    }
    return this.ctx;
  }

  private canPlay(key: string, minIntervalMs: number): boolean {
    const now = performance.now();
    const prev = this.lastSoundTime[key] || 0;
    if (now - prev < minIntervalMs) return false;
    this.lastSoundTime[key] = now;
    return true;
  }

  private playTone(
    freq: number,
    endFreq: number,
    duration: number,
    type: OscillatorType,
    gainVal: number,
    delay = 0
  ) {
    const ctx = this.ensureContext();
    if (!ctx) return;

    const now = ctx.currentTime + delay;
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = type;
    osc.frequency.setValueAtTime(freq, now);
    if (endFreq !== freq) {
      osc.frequency.exponentialRampToValueAtTime(Math.max(20, endFreq), now + duration);
    }

    gain.gain.setValueAtTime(0.0001, now);
    gain.gain.linearRampToValueAtTime(gainVal, now + 0.008);
    gain.gain.exponentialRampToValueAtTime(0.0001, now + duration);

    osc.connect(gain);
    gain.connect(ctx.destination);
    osc.start(now);
    osc.stop(now + duration + 0.02);
  }

  private playNoise(duration: number, filterFreq: number, gainVal: number) {
    const ctx = this.ensureContext();
    if (!ctx) return;
    const sampleRate = ctx.sampleRate;
    const length = Math.floor(sampleRate * duration);
    const buffer = ctx.createBuffer(1, length, sampleRate);
    const data = buffer.getChannelData(0);
    for (let i = 0; i < length; i++) {
      data[i] = Math.random() * 2 - 1;
    }

    const src = ctx.createBufferSource();
    src.buffer = buffer;
    const filter = ctx.createBiquadFilter();
    filter.type = 'bandpass';
    filter.frequency.value = filterFreq;
    filter.Q.value = 1.4;

    const gain = ctx.createGain();
    const now = ctx.currentTime;
    gain.gain.setValueAtTime(gainVal, now);
    gain.gain.exponentialRampToValueAtTime(0.001, now + duration);

    src.connect(filter);
    filter.connect(gain);
    gain.connect(ctx.destination);
    src.start(now);
  }

  public click() {
    if (!this.canPlay('click', 45)) return;
    this.playTone(720, 960, 0.055, 'square', 0.05);
  }

  public order() {
    if (!this.canPlay('order', 80)) return;
    this.playTone(440, 587, 0.07, 'triangle', 0.07);
    this.playTone(587, 660, 0.06, 'triangle', 0.05, 0.04);
  }

  public error() {
    if (!this.canPlay('error', 140)) return;
    this.playTone(190, 130, 0.14, 'sawtooth', 0.07);
  }

  public chop() {
    if (!this.canPlay('chop', 320)) return;
    this.playNoise(0.055, 650, 0.045);
    this.playTone(180, 95, 0.05, 'triangle', 0.04);
  }

  public mine() {
    if (!this.canPlay('mine', 340)) return;
    this.playTone(1350, 880, 0.07, 'square', 0.035);
    this.playNoise(0.04, 2400, 0.025);
  }

  public sword() {
    if (!this.canPlay('sword', 190)) return;
    this.playNoise(0.07, 1900, 0.06);
    this.playTone(620, 290, 0.07, 'sawtooth', 0.04);
  }

  public arrow() {
    if (!this.canPlay('arrow', 180)) return;
    this.playTone(540, 260, 0.08, 'triangle', 0.04);
  }

  public gunpowder() {
    if (!this.canPlay('gun', 180)) return;
    this.playNoise(0.16, 420, 0.11);
    this.playTone(140, 48, 0.15, 'sawtooth', 0.07);
  }

  public buildComplete() {
    if (!this.canPlay('build', 200)) return;
    this.playTone(392, 392, 0.09, 'square', 0.06, 0);
    this.playTone(493.88, 493.88, 0.09, 'square', 0.06, 0.08);
    this.playTone(587.33, 587.33, 0.16, 'square', 0.07, 0.16);
  }

  public alert() {
    if (!this.canPlay('alert', 2500)) return;
    this.playTone(440, 466, 0.15, 'sawtooth', 0.08, 0);
    this.playTone(349, 349, 0.22, 'sawtooth', 0.08, 0.16);
  }

  public ageUp() {
    const notes = [523.25, 659.25, 783.99, 1046.5];
    notes.forEach((n, idx) => {
      this.playTone(n, n, 0.16, 'square', 0.07, idx * 0.11);
    });
  }

  public treatyWarning() {
    this.playTone(587.33, 587.33, 0.18, 'triangle', 0.08, 0);
    this.playTone(440, 440, 0.25, 'triangle', 0.08, 0.2);
  }

  public victory() {
    const notes = [523.25, 659.25, 783.99, 1046.5, 987.77, 1046.5];
    notes.forEach((n, idx) => {
      this.playTone(n, n, 0.2, 'square', 0.08, idx * 0.14);
    });
  }

  public defeat() {
    const notes = [392, 369.99, 349.23, 293.66];
    notes.forEach((n, idx) => {
      this.playTone(n, n, 0.24, 'sawtooth', 0.07, idx * 0.18);
    });
  }
}

export const sfx = new RetroAudioEngine();
