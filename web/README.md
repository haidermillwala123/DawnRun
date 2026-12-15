# Dawn Run, browser version

A playable web port of Dawn Run built with three.js and Vite. It lives beside the Unreal project and does not touch it.

    cd web
    npm install
    npm run dev      # play at http://localhost:5173
    npm run build    # static site in web/dist

Vercel: import the repository and pick the `web-version` branch. The `vercel.json` at the root builds `web/` and serves `web/dist`.

Solo changes from the Unreal game: hold F to get yourself back up (2 tries on Normal), scripted Dr. Vale lines instead of the AI server, and a smaller horde and boss for one player. All models, textures and sounds are generated in code.
