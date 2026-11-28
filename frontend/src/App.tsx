import { ChangeEvent, DragEvent, FormEvent, useCallback, useEffect, useMemo, useState } from 'react';
import {
  Check, Cloud, Download, Eye, FileText, Film, FolderOpen, HardDrive, Image as ImageIcon,
  LogOut, Music, Play, RefreshCw, Search, Server, Trash2, Upload, User as UserIcon, X,
} from 'lucide-react';
import { api, getApiBaseUrl, getSessionToken, setApiBaseUrl, setSessionToken } from './api';
import { FileCategory, FileItem, StorageStats, Tariff, User } from './types';

const CATEGORIES: { id: FileCategory; label: string }[] = [
  { id: 'all', label: 'Все файлы' },
  { id: 'image', label: 'Фото' },
  { id: 'video', label: 'Видео' },
  { id: 'audio', label: 'Музыка' },
  { id: 'document', label: 'Документы и др.' },
];

const TEXT_RE = /\.(txt|md|json|log|csv|xml|ya?ml|[jt]sx?|java|cpp|cc|h|hpp|py|sql|html|css|sh|env|ini)$/i;

const fmtBytes = (b: number) => {
  if (b < 1024) return `${b} Б`;
  const u = ['КБ', 'МБ', 'ГБ', 'ТБ'];
  let v = b / 1024, i = 0;
  while (v >= 1024 && i < u.length - 1) { v /= 1024; i++; }
  return `${v.toFixed(1)} ${u[i]}`;
};

const extOf = (n: string) => {
  const d = n.lastIndexOf('.');
  return d >= 0 && d < n.length - 1 ? n.slice(d + 1, d + 6).toUpperCase() : 'FILE';
};

function catOf(f: FileItem): Exclude<FileCategory, 'all'> {
  const ct = (f.contentType || '').toLowerCase(), n = f.fileName.toLowerCase();
  if (ct.startsWith('image/') || /\.(png|jpe?g|gif|webp|svg|bmp|ico|avif|heic)$/.test(n)) return 'image';
  if (ct.startsWith('video/') || /\.(mp4|webm|mov|mkv|avi|m4v)$/.test(n)) return 'video';
  if (ct.startsWith('audio/') || /\.(mp3|wav|ogg|m4a|flac|aac|opus)$/.test(n)) return 'audio';
  return 'document';
}

function CatIcon({ cat, size = 17 }: { cat: FileCategory; size?: number }) {
  if (cat === 'image') return <ImageIcon size={size} className="cat-image" />;
  if (cat === 'video') return <Film size={size} className="cat-video" />;
  if (cat === 'audio') return <Music size={size} className="cat-audio" />;
  if (cat === 'document') return <FileText size={size} className="cat-document" />;
  return <FolderOpen size={size} className="cat-all" />;
}

export default function App() {
  const [user, setUser] = useState<User | null>(null);
  const [booting, setBooting] = useState(true);
  const [authMode, setAuthMode] = useState<'login' | 'register'>('login');
  const [authForm, setAuthForm] = useState({ username: '', email: '', password: '', telegram: '' });
  const [showApi, setShowApi] = useState(false);
  const [apiUrl, setApiUrl] = useState(getApiBaseUrl());

  const [files, setFiles] = useState<FileItem[]>([]);
  const [stats, setStats] = useState<StorageStats | null>(null);
  const [tariffs, setTariffs] = useState<Tariff[]>([]);
  const [profile, setProfile] = useState({ username: '', telegramUsername: '' });

  const [tab, setTab] = useState<'files' | 'profile'>('files');
  const [cat, setCat] = useState<FileCategory>('all');
  const [search, setSearch] = useState('');
  const [busy, setBusy] = useState(false);
  const [progress, setProgress] = useState<number | null>(null);
  const [dragOver, setDragOver] = useState(false);
  const [preview, setPreview] = useState<FileItem | null>(null);
  const [previewText, setPreviewText] = useState<string | null>(null);
  const [toast, setToast] = useState<{ type: 'ok' | 'err'; text: string } | null>(null);

  const notify = useCallback((type: 'ok' | 'err', text: string) => {
    setToast({ type, text });
    window.setTimeout(() => setToast(null), 3500);
  }, []);

  const syncUser = useCallback((u: User) => {
    setUser(u);
    setProfile({
      username: u.username,
      telegramUsername: u.telegramUsername || '',
    });
  }, []);

  const refresh = useCallback(async () => {
    setBusy(true);
    try {
      const [f, s, t] = await Promise.all([api.listFiles(), api.getStorageStats(), api.getTariffs()]);
      setFiles(f); setStats(s); setTariffs(t);
    } catch (e) {
      notify('err', e instanceof Error ? e.message : 'Ошибка загрузки');
    } finally {
      setBusy(false);
    }
  }, [notify]);

  useEffect(() => {
    if (!getSessionToken()) { setBooting(false); return; }
    api.me()
      .then((u) => { syncUser(u); return refresh(); })
      .catch(() => setSessionToken(null))
      .finally(() => setBooting(false));
  }, [refresh, syncUser]);

  useEffect(() => {
    const onKey = (e: KeyboardEvent) => { if (e.key === 'Escape') { setPreview(null); setShowApi(false); } };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, []);

  async function onAuth(e: FormEvent) {
    e.preventDefault();
    setBusy(true);
    try {
      const res = authMode === 'login'
        ? await api.login(authForm.email, authForm.password)
        : await api.register({
            username: authForm.username,
            email: authForm.email,
            password: authForm.password,
            telegramUsername: authForm.telegram.trim() || undefined,
          });
      setSessionToken(res.token);
      syncUser(res.user);
      await refresh();
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка авторизации');
    } finally {
      setBusy(false);
    }
  }

  const maxFileBytes = stats?.maxFileBytes ?? ((user?.tariffPrice ?? 0) > 0 ? 5 * 1024 ** 3 : 1024 ** 3);
  const maxFileLabel = stats?.maxFileFormatted ?? ((user?.tariffPrice ?? 0) > 0 ? '5.0 GB' : '1.0 GB');

  async function onUpload(list: FileList | null) {
    if (!list?.length) return;
    setProgress(0);
    try {
      for (const f of Array.from(list)) await api.uploadFile(f, setProgress, maxFileBytes);
      await refresh();
      notify('ok', list.length === 1 ? `Загружен: ${list[0].name}` : `Загружено: ${list.length}`);
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка загрузки');
    } finally {
      setProgress(null);
    }
  }

  async function onOpen(item: FileItem) {
    setPreview(item); setPreviewText(null);
    const ct = (item.contentType || '').toLowerCase();
    if (ct.startsWith('text/') || ct === 'application/json' || TEXT_RE.test(item.fileName)) {
      api.fetchTextPreview(item.id).then(setPreviewText).catch(() => setPreviewText('Не удалось открыть текст.'));
    }
  }

  async function onDelete(item: FileItem) {
    if (!window.confirm(`Удалить «${item.fileName}»?`)) return;
    try {
      await api.deleteFile(item.id);
      if (preview?.id === item.id) setPreview(null);
      await refresh();
      notify('ok', `Удалён: ${item.fileName}`);
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка удаления');
    }
  }

  async function onSaveProfile(e: FormEvent) {
    e.preventDefault();
    setBusy(true);
    try {
      syncUser(await api.updateProfile({
        username: profile.username,
        telegramUsername: profile.telegramUsername.trim() || undefined,
      }));
      notify('ok', 'Профиль обновлён');
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка профиля');
    } finally {
      setBusy(false);
    }
  }

  async function onSwitchTariff(t: Tariff) {
    setBusy(true);
    try {
      const res = await api.changeTariff(t.id);
      syncUser(res.user); setStats(res.stats);
      notify('ok', `Тариф «${t.name}» (${t.maxFormatted}) подключён`);
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Не удалось сменить тариф');
    } finally {
      setBusy(false);
    }
  }

  const visible = useMemo(() => {
    const q = search.trim().toLowerCase();
    return files.filter((f) => (cat === 'all' || catOf(f) === cat) && (!q || f.fileName.toLowerCase().includes(q)));
  }, [files, cat, search]);

  if (booting) return <div className="center-screen"><div className="spinner" /></div>;

  return (
    <div className="app">
      {toast && <div className={`toast toast-${toast.type}`}>{toast.text}</div>}

      {!user ? (
        <main className="center-screen">
          <div className="auth-card">
            <div className="row-between">
              <div className="brand"><span className="brand-badge"><Cloud size={18} /></span><span>HSSE Диск</span></div>
              <button type="button" className="icon-btn" onClick={() => setShowApi((v) => !v)} title="API"><Server size={16} /></button>
            </div>

            {showApi && (
              <form className="row-gap" onSubmit={(e) => { e.preventDefault(); setApiBaseUrl(apiUrl); setApiUrl(getApiBaseUrl()); setShowApi(false); }}>
                <input className="input" value={apiUrl} onChange={(e) => setApiUrl(e.target.value)} />
                <button className="btn btn-outline">OK</button>
              </form>
            )}

            <div className="tabs">
              <button type="button" className={authMode === 'login' ? 'active' : ''} onClick={() => setAuthMode('login')}>Вход</button>
              <button type="button" className={authMode === 'register' ? 'active' : ''} onClick={() => setAuthMode('register')}>Регистрация</button>
            </div>

            <form onSubmit={onAuth} className="stack">
              {authMode === 'register' && (
                <input className="input" required minLength={3} placeholder="Имя пользователя" value={authForm.username} onChange={(e) => setAuthForm({ ...authForm, username: e.target.value })} />
              )}
              <input className="input" type="email" required placeholder="Email" value={authForm.email} onChange={(e) => setAuthForm({ ...authForm, email: e.target.value })} />
              <input className="input" type="password" required minLength={6} placeholder="Пароль (от 6 символов)" value={authForm.password} onChange={(e) => setAuthForm({ ...authForm, password: e.target.value })} />
              {authMode === 'register' && (
                <input className="input" placeholder="Telegram (@username, необязательно)" value={authForm.telegram} onChange={(e) => setAuthForm({ ...authForm, telegram: e.target.value })} />
              )}
              <button className="btn btn-primary" disabled={busy}>
                {busy ? 'Подождите...' : authMode === 'login' ? 'Войти' : 'Создать аккаунт'}
              </button>
            </form>
          </div>
        </main>
      ) : (
        <div
          className="drive-layout"
          onDragOver={(e) => { e.preventDefault(); setDragOver(true); }}
          onDragLeave={(e) => { if (e.currentTarget === e.target) setDragOver(false); }}
          onDrop={(e: DragEvent<HTMLDivElement>) => { e.preventDefault(); setDragOver(false); void onUpload(e.dataTransfer.files); }}
        >
          {dragOver && <div className="drop-overlay"><div className="drop-box"><Upload size={34} /><p>Отпустите файлы до {maxFileLabel}</p></div></div>}

          <aside className="sidebar">
            <div className="brand"><span className="brand-badge"><Cloud size={18} /></span><span>HSSE Диск</span></div>

            <label className="btn btn-primary full-w">
              <Upload size={16} />
              <span>{progress !== null ? `Загрузка ${progress}%` : 'Загрузить файл'}</span>
              <input type="file" multiple hidden disabled={progress !== null} onChange={(e: ChangeEvent<HTMLInputElement>) => { void onUpload(e.target.files); e.target.value = ''; }} />
            </label>

            <nav className="nav">
              {CATEGORIES.map((c) => (
                <button key={c.id} className={`nav-item ${tab === 'files' && cat === c.id ? 'active' : ''}`} onClick={() => { setTab('files'); setCat(c.id); }}>
                  <CatIcon cat={c.id} size={16} /><span>{c.label}</span>
                </button>
              ))}
              <div className="nav-sep" />
              <button className={`nav-item ${tab === 'profile' ? 'active' : ''}`} onClick={() => setTab('profile')}>
                <UserIcon size={16} className="cat-profile" /><span>Профиль и тариф</span>
              </button>
            </nav>

            <div className="quota-box">
              <div className="row-between quota-head">
                <span className="row-gap"><HardDrive size={14} /> Хранилище</span>
                <span className="tariff-pill">{stats?.tariffName ?? user.tariffName ?? 'Free'}</span>
              </div>
              <div className="quota-track"><div className="quota-fill" style={{ width: `${Math.min(100, stats?.usagePercent ?? 0)}%` }} /></div>
              <div className="quota-meta"><strong>{stats?.usedFormatted ?? '0 B'}</strong> из {stats?.maxFormatted ?? '5.0 GB'} ({(stats?.usagePercent ?? 0).toFixed(1)}%)</div>
            </div>
          </aside>

          <main className="main">
            <header className="topbar">
              {tab === 'files' ? (
                <div className="search-box">
                  <Search size={16} />
                  <input value={search} onChange={(e) => setSearch(e.target.value)} placeholder={`Поиск файлов (до ${maxFileLabel})...`} />
                  {search && <button className="clear-btn" onClick={() => setSearch('')}><X size={14} /></button>}
                </div>
              ) : <h2 className="page-title">Профиль и тарифы</h2>}

              <div className="row-gap">
                <button className="icon-btn" onClick={() => void refresh()} title="Обновить"><RefreshCw size={16} className={busy ? 'spin' : ''} /></button>
                <div className="user-pill" onClick={() => setTab('profile')}>
                  <span className="avatar">{user.username[0].toUpperCase()}</span>
                  <span>{user.username}</span>
                  <button className="icon-btn" onClick={(e) => { e.stopPropagation(); void api.logout().then(() => { setUser(null); setFiles([]); setStats(null); setPreview(null); setTab('files'); }); }} title="Выйти"><LogOut size={15} /></button>
                </div>
              </div>
            </header>

            <section className="content">
              {tab === 'profile' ? (
                <div className="stack">
                  <form className="panel" onSubmit={onSaveProfile}>
                    <h3>Профиль</h3>
                    <div className="grid-auto">
                      <label className="field"><span>Email</span><input className="input" value={user.email} disabled /></label>
                      <label className="field"><span>Имя</span><input className="input" required minLength={3} value={profile.username} onChange={(e) => setProfile({ ...profile, username: e.target.value })} /></label>
                      <label className="field"><span>Telegram</span><input className="input" placeholder="@username" value={profile.telegramUsername} onChange={(e) => setProfile({ ...profile, telegramUsername: e.target.value })} /></label>
                    </div>
                    <button className="btn btn-primary mt-12" disabled={busy}>Сохранить</button>
                  </form>

                  <div className="panel">
                    <h3>Подключение с другого устройства</h3>
                    <p className="muted-sm">Укажите HTTPS-адрес туннеля (`docker logs hsse-tunnel`) или IP в вашей сети, чтобы открыть Диск с телефона или другого ПК.</p>
                    <form className="row-gap" onSubmit={(e) => { e.preventDefault(); setApiBaseUrl(apiUrl); setApiUrl(getApiBaseUrl()); void refresh(); notify('ok', `API: ${getApiBaseUrl()}`); }}>
                      <input className="input" value={apiUrl} onChange={(e) => setApiUrl(e.target.value)} placeholder="https://xxxx.trycloudflare.com" />
                      <button className="btn btn-outline">Сохранить</button>
                      <button type="button" className="btn btn-outline" onClick={() => { const link = `${window.location.origin}${window.location.pathname}?api=${encodeURIComponent(apiUrl)}`; void navigator.clipboard?.writeText(link); notify('ok', 'Ссылка скопирована'); }}>Копировать ссылку</button>
                    </form>
                  </div>

                  <div className="panel">
                    <h3>Тарифы</h3>
                    <p className="muted-sm">Занято {stats?.usedFormatted ?? '0 B'} из {stats?.maxFormatted ?? '5.0 GB'}. В MVP переключение бесплатное.</p>
                    <div className="grid-auto">
                      {tariffs.map((t) => {
                        const active = user.tariffId === t.id;
                        const fileCap = t.maxFileFormatted ?? (t.price > 0 ? '5.0 GB' : '1.0 GB');
                        return (
                          <div key={t.id} className={`tariff-card ${active ? 'tariff-active' : ''}`}>
                            <div className="row-between"><strong>{t.name}</strong>{active && <span className="tariff-pill">Активен</span>}</div>
                            <div className="price">{t.price} ₽ <span>/ мес</span></div>
                            <div className="cap">{t.maxFormatted}</div>
                            <ul className="feat-list">
                              <li><Check size={14} /> {t.maxFormatted} в S3</li>
                              <li><Check size={14} /> До {t.countUser} польз.</li>
                              <li><Check size={14} /> Файл до {fileCap} и медиаплеер</li>
                            </ul>
                            <button type="button" className={`btn ${active ? 'btn-outline' : 'btn-primary'}`} disabled={active || busy} onClick={() => void onSwitchTariff(t)}>
                              {active ? 'Текущий тариф' : 'Выбрать бесплатно'}
                            </button>
                          </div>
                        );
                      })}
                    </div>
                  </div>
                </div>
              ) : visible.length === 0 ? (
                <div className="empty-box"><FolderOpen size={36} /><p>{search ? 'Ничего не найдено' : `Перетащите файлы до ${maxFileLabel} или нажмите «Загрузить файл»`}</p></div>
              ) : (
                <div className="file-grid">
                  {visible.map((item) => {
                    const c = catOf(item), url = api.getStreamUrl(item.id), media = c === 'video' || c === 'audio';
                    return (
                      <article key={item.id} className="file-card" onClick={() => void onOpen(item)}>
                        <div className={`card-preview preview-${c}`}>
                          {c === 'image' ? <img src={url} alt={item.fileName} loading="lazy" /> : (
                            <div className="file-sheet"><CatIcon cat={c} size={26} /><span className={`ext-badge badge-${c}`}>{extOf(item.fileName)}</span></div>
                          )}
                          {media && <span className={`play-badge cat-${c}`}><Play size={14} /></span>}
                        </div>
                        <div className="card-info">
                          <div className="card-title" title={item.fileName}>{item.fileName}</div>
                          <div className="card-sub">{fmtBytes(item.sizeByte)} · {new Date(item.createdAt).toLocaleDateString('ru-RU')}</div>
                        </div>
                        <div className="card-actions" onClick={(e) => e.stopPropagation()}>
                          <button className="icon-btn" onClick={() => void onOpen(item)}>{media ? <Play size={14} /> : <Eye size={14} />}</button>
                          <a className="icon-btn" href={url} download={item.fileName}><Download size={14} /></a>
                          <button className="icon-btn btn-danger" onClick={() => void onDelete(item)}><Trash2 size={14} /></button>
                        </div>
                      </article>
                    );
                  })}
                </div>
              )}
            </section>
          </main>
        </div>
      )}

      {preview && (
        <div className="modal-backdrop" onClick={() => setPreview(null)}>
          <div className="modal" onClick={(e) => e.stopPropagation()}>
            <div className="modal-head">
              <strong>{preview.fileName}</strong>
              <div className="row-gap">
                <a className="btn btn-outline" href={api.getStreamUrl(preview.id)} download={preview.fileName}><Download size={14} /> Скачать</a>
                <button className="icon-btn" onClick={() => setPreview(null)}><X size={18} /></button>
              </div>
            </div>
            <div className="modal-body">
              {catOf(preview) === 'image' && <img src={api.getStreamUrl(preview.id)} alt={preview.fileName} className="media-el" />}
              {catOf(preview) === 'video' && <video src={api.getStreamUrl(preview.id)} controls autoPlay className="media-el" />}
              {catOf(preview) === 'audio' && <audio src={api.getStreamUrl(preview.id)} controls autoPlay className="full-w" />}
              {catOf(preview) === 'document' && (
                previewText !== null ? <pre className="text-preview">{previewText}</pre>
                : (preview.contentType || '').includes('pdf') ? <iframe src={api.getStreamUrl(preview.id)} title={preview.fileName} className="pdf-el" />
                : <div className="doc-fallback"><FileText size={36} /><p>Предпросмотр недоступен — нажмите «Скачать».</p></div>
              )}
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
