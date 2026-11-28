import { AuthResponse, FileItem, StorageStats, Tariff, User } from './types';

const TOKEN_KEY = 'hsse_cloud_token';
const API_URL_KEY = 'hsse_cloud_api_url';
const MULTIPART_THRESHOLD = 10 * 1024 * 1024; // 10 MiB

export const MAX_FILE_SIZE_BYTES = 5 * 1024 * 1024 * 1024; // 5 GiB

function defaultApiUrl(): string {
  if (typeof window === 'undefined') return 'http://localhost:8082';
  const { protocol, hostname } = window.location;
  if (protocol === 'http:' && hostname && hostname !== 'localhost' && hostname !== '127.0.0.1') {
    return `http://${hostname}:8082`;
  }
  return 'http://localhost:8082';
}

export function getApiBaseUrl(): string {
  if (typeof window !== 'undefined') {
    const param = new URLSearchParams(window.location.search).get('api');
    if (param) {
      const cleaned = param.trim().replace(/\/+$/, '');
      if (cleaned) {
        localStorage.setItem(API_URL_KEY, cleaned);
        return cleaned;
      }
    }
  }
  const saved = localStorage.getItem(API_URL_KEY);
  if (!saved || saved === 'http://localhost:8080') {
    return defaultApiUrl();
  }
  return saved;
}

export function setApiBaseUrl(url: string): void {
  const cleaned = url.trim().replace(/\/+$/, '');
  if (cleaned) {
    localStorage.setItem(API_URL_KEY, cleaned);
  } else {
    localStorage.removeItem(API_URL_KEY);
  }
}

export function getSessionToken(): string | null {
  return localStorage.getItem(TOKEN_KEY);
}

export function setSessionToken(token: string | null): void {
  if (token) {
    localStorage.setItem(TOKEN_KEY, token);
  } else {
    localStorage.removeItem(TOKEN_KEY);
  }
}

async function request<T>(path: string, options: RequestInit = {}): Promise<T> {
  const baseUrl = getApiBaseUrl();
  const token = getSessionToken();

  const headers = new Headers(options.headers || {});
  if (!headers.has('Content-Type') && typeof options.body === 'string') {
    headers.set('Content-Type', 'application/json');
  }
  if (token) {
    headers.set('Authorization', `Bearer ${token}`);
  }

  const res = await fetch(`${baseUrl}${path}`, {
    ...options,
    headers,
  });

  if (res.status === 401) {
    setSessionToken(null);
  }

  const text = await res.text();
  let data: unknown = null;
  if (text) {
    try {
      data = JSON.parse(text);
    } catch {
      data = { message: text };
    }
  }

  if (!res.ok) {
    const msg =
      (data as { message?: string })?.message || `Ошибка сервера (HTTP ${res.status})`;
    throw new Error(msg);
  }

  return data as T;
}

export const api = {
  register(payload: {
    username: string;
    email: string;
    password: string;
    phoneNumber?: string;
    telegramUsername?: string;
  }): Promise<AuthResponse> {
    return request('/api/v1/auth/register', {
      method: 'POST',
      body: JSON.stringify(payload),
    });
  },

  login(email: string, password: string): Promise<AuthResponse> {
    return request('/api/v1/auth/login', {
      method: 'POST',
      body: JSON.stringify({ email, password }),
    });
  },

  async logout(): Promise<void> {
    try {
      await request('/api/v1/auth/logout', { method: 'POST' });
    } finally {
      setSessionToken(null);
    }
  },

  me(): Promise<User> {
    return request('/api/v1/auth/me');
  },

  getTariffs(): Promise<Tariff[]> {
    return request('/api/v1/tariffs');
  },

  updateProfile(payload: {
    username: string;
    telegramUsername?: string;
  }): Promise<User> {
    return request('/api/v1/profile', {
      method: 'PUT',
      body: JSON.stringify(payload),
    });
  },

  changeTariff(tariffId: string): Promise<{ user: User; stats: StorageStats }> {
    return request('/api/v1/profile/tariff', {
      method: 'POST',
      body: JSON.stringify({ tariffId }),
    });
  },

  getStorageStats(): Promise<StorageStats> {
    return request('/api/v1/storage/stats');
  },

  listFiles(): Promise<FileItem[]> {
    return request('/api/v1/files');
  },

  async uploadFile(
    file: File,
    onProgress?: (percent: number) => void,
    maxFileBytes: number = MAX_FILE_SIZE_BYTES,
  ): Promise<FileItem> {
    if (file.size > maxFileBytes) {
      throw new Error(
        maxFileBytes <= 1024 ** 3
          ? 'На бесплатном тарифе максимальный файл — 1 ГБ (перейдите на Pro для 5 ГБ)'
          : 'Файл превышает максимальный лимит 5 ГБ',
      );
    }

    const contentType = file.type || 'application/octet-stream';
    if (file.size <= MULTIPART_THRESHOLD) {
      onProgress?.(10);
      const q = new URLSearchParams({
        fileName: file.name,
        contentType,
      });
      const res = await request<FileItem>(`/api/v1/files/upload?${q.toString()}`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' },
        body: file,
      });
      onProgress?.(100);
      return res;
    }

    const init = await request<{
      fileId: string;
      uploadId: string;
      partSize: number;
    }>('/api/v1/files/multipart/init', {
      method: 'POST',
      body: JSON.stringify({
        fileName: file.name,
        contentType,
        sizeBytes: file.size,
      }),
    });

    const partSize = init.partSize || MULTIPART_THRESHOLD;
    const totalParts = Math.ceil(file.size / partSize);

    try {
      for (let partNumber = 1; partNumber <= totalParts; partNumber++) {
        const start = (partNumber - 1) * partSize;
        const end = Math.min(file.size, start + partSize);
        const chunk = file.slice(start, end);

        const q = new URLSearchParams({
          uploadId: init.uploadId,
          partNumber: String(partNumber),
        });
        await request(`/api/v1/files/multipart/${init.fileId}/part?${q.toString()}`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/octet-stream' },
          body: chunk,
        });
        onProgress?.(Math.round((partNumber / totalParts) * 98));
      }

      const done = await request<FileItem>(
        `/api/v1/files/multipart/${init.fileId}/complete`,
        {
          method: 'POST',
          body: JSON.stringify({ uploadId: init.uploadId }),
        },
      );
      onProgress?.(100);
      return done;
    } catch (err) {
      await request(
        `/api/v1/files/multipart/${init.fileId}?uploadId=${encodeURIComponent(init.uploadId)}`,
        { method: 'DELETE' },
      ).catch(() => {});
      throw err;
    }
  },

  deleteFile(fileId: string): Promise<{ id: string; status: string }> {
    return request(`/api/v1/files/${fileId}`, { method: 'DELETE' });
  },

  getStreamUrl(fileId: string): string {
    const baseUrl = getApiBaseUrl();
    const token = getSessionToken() || '';
    return `${baseUrl}/api/v1/files/${fileId}/download?token=${encodeURIComponent(token)}`;
  },

  async fetchTextPreview(fileId: string): Promise<string> {
    const res = await fetch(this.getStreamUrl(fileId), {
      headers: { Range: 'bytes=0-262143' },
    });
    if (!res.ok) {
      throw new Error(`Ошибка загрузки текста (${res.status})`);
    }
    return res.text();
  },
};
