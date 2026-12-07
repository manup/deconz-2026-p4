# Make your own web app

p4 serves its web app from a directory of static files. The one it comes with is an example: make your own, in any style and of any size, with a coding agent, and point p4 at it. This guide says where the files go, what p4 serves of them, and what the app can call.

## Where it goes

Put the app in a directory of its own with an `index.html` at its top, and start p4 with `--http-root` naming it:

```sh
./build/deconz --http-root=$HOME/my-webapp
```

Without the option p4 serves its own web app, from `webapp/` in the directory an install puts it, such as `/usr/local/share/deconz-p4/webapp`. `./build/deconz --help` names the place your build looks. If the directory isn't there, p4 says so in its log, naming `--http-root`, and the REST API runs all the same.

The shipped app's source is `webapp/` in the p4 tree. Read it, or copy it to start from.

p4 reads each file when the browser asks for it, so an edit shows on the next reload, with no restart.

## What p4 serves

- `/` is `index.html`, and so is a directory's path. A directory without an `index.html` is not listed.
- A file by its extension: `.html`, `.css`, `.js` and `.mjs`, `.json`, `.map`, `.webmanifest`, `.txt`, `.svg`, `.png`, `.jpg`, `.gif`, `.webp`, `.ico`, `.woff`, `.woff2` and `.wasm`. Anything else comes as `application/octet-stream`.
- Files of up to 64 MiB.
- Never a file whose name or directory starts with a dot, nor one outside the directory, also not through a link.
- Nothing at all from a directory that holds p4's data directory, where `zll.db` lies.

Every file comes with `Cache-Control: no-cache` and an ETag, so a reload asks again but gets a short 304 while the file is unchanged.

The page runs under p4's Content-Security-Policy: every script, stylesheet, font and image from the same host and port, images also as `data:` URLs, no inline script or style, and no frames. So keep libraries and fonts in the directory rather than on a CDN, load scripts as files, `<script type="module" src="js/main.js">`, and style through stylesheets or from script.

## What stays p4's

These paths are p4's whatever the directory holds, in any case, so give no file or directory their names:

- `/api` and every path under it: the REST API and its event stream.
- `/stats`: a snapshot of the process, which the shipped app's Stats page reads.
- `/description.xml`: what tells the network the gateway is there.

## What the app can call

Everything is on the host and port the page came from, so the app needs no address of its own.

- **An API key.** The REST API needs one. Make it on the gateway's own machine, and let the user paste it into the app; the shipped app keeps it in the browser:

  ```sh
  curl -X POST -d '{"devicetype":"my-webapp"}' http://localhost:8080/api
  ```

- **The REST API.** [REST API coverage](../rest-api.md) lists what p4 serves. The calls of each resource are on their own page: [devices](../api/devices.md), with each device's commands, [lights](../api/lights.md), [sensors](../api/sensors.md), [groups](../api/groups.md), [config](../api/config.md), which opens joining, [alarm systems](../api/alarmsystems.md) and [resource links](../api/resourcelinks.md).
- **The event stream.** A WebSocket on any path but `/stats` and `/api/<apikey>/devices/requests`, such as `/`, needs no API key and tells of lights', sensors', groups' and the alarm system's changes. A text `{"aps": true}` on it adds each APS frame for a network map, `{"graphics": true}` each graphic uploaded or deleted ([devices](../api/devices.md#events), [graphics](../api/graphics.md#events)).
- **A request's outcome.** A WebSocket on `/api/<apikey>/devices/requests` tells when a command sent to a device has been handled ([devices](../api/devices.md#events)).
- **Graphics.** [The graphics calls](../api/graphics.md) list, upload and serve graphic files, such as floor plans and device pictures, in [their format](../formats/graphics.md). The shipped app's `webapp/js/grph.js` reads and draws them; copy it to draw them in yours, and see [Make your own floor plan](floor-plan.md) for a plan of the home.

## With an agent

Give the agent this page, the API pages above and the shipped app as an example. Point `--http-root` at the directory it works in, and reload the page to see each change.

## Related docs

- [webapp](../modules/webapp.md): the shipped web app, and how p4 feeds it.
- [http](../modules/http.md): the server that serves the files and the API on one port.
