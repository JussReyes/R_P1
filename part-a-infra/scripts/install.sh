#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CHART_DIR="${SCRIPT_DIR}/../helm/proxy-stack"

RELEASE_NAME="${RELEASE_NAME:-proxy-stack}"
NAMESPACE="${NAMESPACE:-ic7602-p1}"

if ! command -v helm >/dev/null 2>&1; then
  echo "Error: 'helm' no está instalado o no está en el PATH." >&2
  exit 1
fi

if ! command -v kubectl >/dev/null 2>&1; then
  echo "Error: 'kubectl' no está instalado o no está en el PATH." >&2
  exit 1
fi

helm upgrade --install "${RELEASE_NAME}" "${CHART_DIR}" \
  --namespace "${NAMESPACE}" \
  --create-namespace \
  --wait \
  --timeout 3m \
  "$@"

kubectl get pods,svc -n "${NAMESPACE}"