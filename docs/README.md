# OCUDU Documentation

This directory contains the automated API documentation generation (Doxygen) for OCUDU code.

Project operational documentation also includes the
[container security report guide](./container_security_reports.md).

## Structure

```txt
docs/
├── .env                     # env file for docker-compose
├── docker-compose.yml       # Docker services for documentation
├── doxygen/                 # Doxygen project
├── container_security_reports.md # Container security report access and maintenance
└── README.md                # This file
```

## Docker Services

### Usage

Builds doxygen locally with

```bash
docker compose -f docs/docker-compose.yml up
```

You can select another doxygen target using the environmental variable

```bash
DOXYGEN_TARGET=doxygen-support docker compose -f docs/docker-compose.yml up
```

### Environment Variables

To run the docker-compose, you may need to adjust the variables defined in the .env file.

- `UID`/`GID`: Your user/group IDs for file permissions in Docker
