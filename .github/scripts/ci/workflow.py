"""Generate the CI workflow from the stage plan and the checked-in template."""

from pathlib import Path

from .config import REPOSITORY_ROOT

TEMPLATE_PATH = REPOSITORY_ROOT / ".github" / "ci" / "ci-validation.yml.in"

BUILD_JOB_TEMPLATE = """  build-stage-@@STAGE@@:
    name: ${{ matrix.display_name }}
    needs: @@NEEDS@@
    if: @@CONDITION@@
    runs-on: ${{ matrix.os }}
    strategy:
      fail-fast: false
      matrix: ${{ fromJSON(needs.plan.outputs.build_@@STAGE@@) }}
    steps:
      - uses: actions/checkout@v4
      - uses: ./.github/actions/build-module
        with:
          stage: "@@STAGE@@"
          preset: ${{ matrix.preset }}
          platform: ${{ matrix.platform }}
          graphics: ${{ matrix.graphics }}
          module: ${{ matrix.module }}
          vcpkg_feed_url: ${{ env.VCPKG_FEED_URL }}
          vcpkg_cache_token: ${{ secrets.VCPKG_PAT_TOKEN || github.token }}
"""

TEST_JOB_TEMPLATE = """  test-stage-@@STAGE@@:
    name: ${{ matrix.display_name }}
    needs: [plan, validate-plan, build-stage-@@STAGE@@]
    if: @@CONDITION@@
    runs-on: ${{ matrix.os }}
    strategy:
      fail-fast: false
      matrix: ${{ fromJSON(needs.plan.outputs.test_@@STAGE@@) }}
    steps:
      - uses: actions/checkout@v4
      - uses: ./.github/actions/test-module
        with:
          stage: "@@STAGE@@"
          preset: ${{ matrix.preset }}
          platform: ${{ matrix.platform }}
          graphics: ${{ matrix.graphics }}
          test_targets: ${{ matrix.test_targets }}
          test_labels: ${{ matrix.test_labels }}
          extra_targets: ${{ matrix.extra_targets }}
          vcpkg_feed_url: ${{ env.VCPKG_FEED_URL }}
          vcpkg_cache_token: ${{ secrets.VCPKG_PAT_TOKEN || github.token }}
"""


def _render_plan_outputs(stage_count: int) -> str:
    lines = []
    for stage in range(stage_count):
        for key in ("build", "test", "build_needed", "test_needed"):
            lines.append(
                f"      {key}_{stage}: ${{{{ steps.plan.outputs.{key}_{stage} }}}}"
            )
    lines.append("      package_needed: ${{ steps.plan.outputs.package_needed }}")
    lines.append(
        "      plan_validation_needed: ${{ steps.plan.outputs.plan_validation_needed }}"
    )
    return "\n".join(lines)


def _build_job_needs(stage: int) -> str:
    if stage == 0:
        return "[plan, validate-plan]"
    return f"[plan, validate-plan, build-stage-{stage - 1}]"


def _previous_build_condition(stage: int) -> str:
    previous = stage - 1
    return (
        f"((needs.plan.outputs.build_needed_{previous} == 'true'"
        f" && needs['build-stage-{previous}'].result == 'success')"
        f" || (needs.plan.outputs.build_needed_{previous} == 'false'"
        f" && needs['build-stage-{previous}'].result == 'skipped'))"
    )


def _build_job_condition(stage: int) -> str:
    parts = [
        "!cancelled()",
        f"needs.plan.outputs.build_needed_{stage} == 'true'",
        "needs.validate-plan.result == 'success'",
    ]
    if stage > 0:
        parts.append(_previous_build_condition(stage))
    return "${{ " + " && ".join(parts) + " }}"


def _test_job_condition(stage: int) -> str:
    parts = [
        "!cancelled()",
        f"needs.plan.outputs.test_needed_{stage} == 'true'",
        "needs.validate-plan.result == 'success'",
        (
            f"((needs.plan.outputs.build_needed_{stage} == 'true'"
            f" && needs['build-stage-{stage}'].result == 'success')"
            f" || (needs.plan.outputs.build_needed_{stage} == 'false'"
            f" && needs['build-stage-{stage}'].result == 'skipped'))"
        ),
    ]
    return "${{ " + " && ".join(parts) + " }}"


def _render_build_job(stage: int) -> str:
    return (
        BUILD_JOB_TEMPLATE
        .replace("@@STAGE@@", str(stage))
        .replace("@@NEEDS@@", _build_job_needs(stage))
        .replace("@@CONDITION@@", _build_job_condition(stage))
    )


def _render_test_job(stage: int) -> str:
    return (
        TEST_JOB_TEMPLATE
        .replace("@@STAGE@@", str(stage))
        .replace("@@CONDITION@@", _test_job_condition(stage))
    )


def render_workflow(plan: dict) -> str:
    stage_count = max(
        len(variant["stages"])
        for variant in plan["variants"].values()
    )
    stage_jobs = []
    for stage in range(stage_count):
        stage_jobs.append(_render_build_job(stage))
        stage_jobs.append(_render_test_job(stage))
    template = TEMPLATE_PATH.read_text(encoding="utf-8")
    return (
        template
        .replace("@@PLAN_OUTPUTS@@", _render_plan_outputs(stage_count))
        .replace("@@STAGE_JOBS@@", "\n".join(stage_jobs))
    )
