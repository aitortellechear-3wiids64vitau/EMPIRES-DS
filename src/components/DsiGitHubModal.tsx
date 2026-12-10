import React, { useState } from 'react';
import { Check, Copy, Cpu, GitBranch, X } from 'lucide-react';

interface DsiGitHubModalProps {
  onClose: () => void;
}

const GIT_COMMANDS = `git init
git add .
git commit -m "Empires DS: RTS 256x192 con LAN y base DSi"
git branch -M main
git remote add origin https://github.com/TU_USUARIO/empires-ds.git
git push -u origin main`;

export const DsiGitHubModal: React.FC<DsiGitHubModalProps> = ({ onClose }) => {
  const [copied, setCopied] = useState(false);

  const handleCopy = () => {
    navigator.clipboard?.writeText(GIT_COMMANDS).catch(() => {});
    setCopied(true);
    window.setTimeout(() => setCopied(false), 1800);
  };

  return (
    <div className="fixed inset-0 z-50 bg-slate-950/85 backdrop-blur-sm flex items-center justify-center p-4">
      <div className="w-full max-w-2xl bg-slate-900 border border-slate-700 rounded-xl p-6 shadow-2xl space-y-4 max-h-[90vh] overflow-y-auto">
        <div className="flex items-center justify-between border-b border-slate-800 pb-3">
          <div className="flex items-center gap-2">
            <Cpu className="w-5 h-5 text-sky-400" />
            <h2 className="text-base font-bold text-white">
              Port a Nintendo DSi (TWL) y Repositorio GitHub
            </h2>
          </div>
          <button
            onClick={onClose}
            className="p-1.5 rounded-lg bg-slate-800 hover:bg-slate-700 text-slate-300 cursor-pointer"
          >
            <X className="w-4 h-4" />
          </button>
        </div>

        <div className="space-y-3 text-xs text-slate-300 leading-relaxed">
          <div className="bg-slate-950/70 border border-slate-800 rounded-lg p-3.5 space-y-1.5">
            <h3 className="font-semibold text-amber-400">
              Especificaciones listas para Nintendo DSi (16 MB RAM / 133 MHz ARM9)
            </h3>
            <p>• Resolución exacta 256×192 en ambas pantallas con intercambio Superior/Inferior.</p>
            <p>• Control 100% sin L ni R: pantalla táctil + cruceta D-Pad + A/B/X/Y/START/SELECT.</p>
            <p>• Mapa fijo de 56×56 casillas y pathfinding A* compatible con memoria estática en C/C++ (BlocksDS / devkitARM + libnds).</p>
            <p>• Protocolo LAN por sockets (`server.ts` / WebSocket) listo para adaptar a `dswifi` en puerto local.</p>
          </div>

          <div className="bg-slate-950/70 border border-slate-800 rounded-lg p-3.5 space-y-2">
            <div className="flex items-center justify-between">
              <h3 className="font-semibold text-sky-400 flex items-center gap-1.5">
                <GitBranch className="w-3.5 h-3.5" />
                <span>Subir a GitHub (con CI incluido en .github/workflows/dsi-port.yml)</span>
              </h3>
              <button
                onClick={handleCopy}
                className="px-2.5 py-1 rounded bg-slate-800 hover:bg-slate-700 text-slate-200 flex items-center gap-1 cursor-pointer"
              >
                {copied ? <Check className="w-3 h-3 text-emerald-400" /> : <Copy className="w-3 h-3" />}
                <span>{copied ? 'Copiado' : 'Copiar'}</span>
              </button>
            </div>
            <pre className="bg-slate-900 border border-slate-800 rounded p-2.5 text-[11px] font-mono-num text-emerald-300 overflow-x-auto">
              {GIT_COMMANDS}
            </pre>
            <p className="text-slate-400">
              El repositorio ya incluye el código C nativo en <code className="text-slate-200">dsi-homebrew/</code> y el workflow <code className="text-slate-200">.github/workflows/dsi-port.yml</code> activo con <code className="text-slate-200">devkitpro/devkitarm</code>, que compila y publica el archivo <code className="text-emerald-300">empires-ds.nds</code> en la pestaña <strong>Actions → Artifacts</strong> de GitHub.
            </p>
          </div>
        </div>

        <div className="flex justify-end pt-2">
          <button
            onClick={onClose}
            className="px-4 py-2 bg-blue-600 hover:bg-blue-500 text-white text-xs font-semibold rounded-lg cursor-pointer"
          >
            Entendido
          </button>
        </div>
      </div>
    </div>
  );
};
