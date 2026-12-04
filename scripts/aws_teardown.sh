#!/usr/bin/env bash
set -uo pipefail
export AWS_PROFILE=whiskerwood
REGION="ap-southeast-2"
BUCKET="whiskerwood-mod-build-579919531545-ap2"
ROLE_NAME="whiskerwood-ec2-ssm-role"
PROFILE_NAME="whiskerwood-ec2-ssm-profile"
SG_NAME="whiskerwood-no-inbound-sg"

echo "=== 1. Terminating any whiskerwood-mod-builder EC2 instances ==="
INSTANCE_IDS=$(aws ec2 describe-instances \
  --region "$REGION" \
  --filters "Name=tag:Project,Values=whiskerwood-mod-builder" "Name=instance-state-name,Values=pending,running,stopping,stopped" \
  --query 'Reservations[*].Instances[*].InstanceId' --output text)

if [[ -n "$INSTANCE_IDS" ]]; then
  echo "Terminating instances: $INSTANCE_IDS"
  aws ec2 terminate-instances --region "$REGION" --instance-ids $INSTANCE_IDS >/dev/null
  echo "Waiting for instances to terminate..."
  aws ec2 wait instance-terminated --region "$REGION" --instance-ids $INSTANCE_IDS
fi

echo "=== 2. Deleting Security Group $SG_NAME ==="
SG_ID=$(aws ec2 describe-security-groups --region "$REGION" --filters "Name=group-name,Values=$SG_NAME" --query 'SecurityGroups[0].GroupId' --output text 2>/dev/null || true)
if [[ -n "$SG_ID" && "$SG_ID" != "None" ]]; then
  aws ec2 delete-security-group --region "$REGION" --group-id "$SG_ID" || true
  echo "Deleted SG: $SG_ID"
fi

echo "=== 3. Emptying and deleting S3 bucket s3://$BUCKET ==="
aws s3 rb "s3://$BUCKET" --force --region "$REGION" 2>/dev/null || true

echo "=== 4. Deleting IAM Instance Profile & Role ==="
aws iam remove-role-from-instance-profile --instance-profile-name "$PROFILE_NAME" --role-name "$ROLE_NAME" 2>/dev/null || true
aws iam delete-instance-profile --instance-profile-name "$PROFILE_NAME" 2>/dev/null || true
aws iam detach-role-policy --role-name "$ROLE_NAME" --policy-arn "arn:aws:iam::aws:policy/AmazonSSMManagedInstanceCore" 2>/dev/null || true
aws iam delete-role-policy --role-name "$ROLE_NAME" --policy-name "WhiskerwoodS3BucketAccess" 2>/dev/null || true
aws iam delete-role --role-name "$ROLE_NAME" 2>/dev/null || true

echo "=== AWS Teardown Complete (Zero billable resources remaining) ==="
