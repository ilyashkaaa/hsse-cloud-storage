# HSSE Cloud Storage

Cloud storage for desktop and mobile browsers with nested folders, search, file uploads and downloads, media previews, storage plans, and notifications via Telegram and SMTP.

The frontend uses React and TypeScript. The API and notification service use C++ with Drogon, and the user and plans service uses Java 21. RustFS stores files, and PostgreSQL stores metadata.

## Local setup

You need Docker Compose, Node.js 22, and PostgreSQL 16 running on port 5432.

```bash
git clone https://github.com/ilyashkaaa/hsse-cloud-storage.git
cd hsse-cloud-storage
cp .env.example .env
```

Create the `cloud` role and the `cloud_storage` database in PostgreSQL. Docker Compose expects the role password to be `cloud_password` by default. If you choose a different password, set `POSTGRES_PASSWORD` in `.env`.

```bash
createuser -h localhost --pwprompt cloud
createdb -h localhost --owner=cloud cloud_storage
psql -h localhost -U cloud -d cloud_storage -v ON_ERROR_STOP=1 \
  -f cloud-storage-core/src/main/resources/schema.sql
docker compose up -d --build
npm --prefix frontend ci
npm --prefix frontend run dev
```

Open the web app at [localhost:5173](http://localhost:5173). To check the API, open [localhost:8082/api/v1/tariffs](http://localhost:8082/api/v1/tariffs). On a phone connected to the same network, open the computer’s IP address on port 5173.

## GitHub Pages

The [GitHub Actions workflow](.github/workflows/pages.yml) deploys the frontend. Set the `VITE_API_URL` repository variable to the public HTTPS address of the API.
