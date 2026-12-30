#!/usr/bin/env bash
set -euo pipefail

RELEASE_NAME="${RELEASE_NAME:-proxy-stack}"
NAMESPACE="${NAMESPACE:-ic7602-p1}"

if ! command -v helm >/dev/null 2>&1 || ! command -v kubectl >/dev/null 2>&1; then
  echo "Error: se requieren 'helm' y 'kubectl' instalados." >&2
  exit 1
fi

if helm status "${RELEASE_NAME}" -n "${NAMESPACE}" >/dev/null 2>&1; then
  helm uninstall "${RELEASE_NAME}" --namespace "${NAMESPACE}"
fi


kubectl delete namespace "${NAMESPACE}" --ignore-not-found
