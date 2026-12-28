# Security Policy

## Supported versions

Only the newest release and the newest code on `main` are supported.

## Reporting a vulnerability

Please do not describe a vulnerability in a public issue. Contact a maintainer privately, through GitHub Private
Vulnerability Reporting on the repository's *Security* tab where it is enabled.

Include a description, steps to reproduce if you have them, and your assessment of the impact.

## Scope

Nola handles personal messages and local data. Issues in scope include memory-safety problems, mishandling of
local credentials or message data, and anything that could expose a user's data to another party. Nola has no
servers of its own. Your session and local message database stay on your machine. The app connects to Zalo's servers
and to OpenStreetMap for location previews.
