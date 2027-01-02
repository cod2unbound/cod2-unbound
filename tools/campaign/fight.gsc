// The native host supplies a current, visible opponent and schedules the
// next decision. Keep animation selection and magazine state in the VM.
#using_animtree ("generic_human");

// Returning to the host between decisions must not start another shot
// while the installed skill script is waiting for the player to recover.
prepareBurst()
{
    self.campaignWaiting = true;
    self maps\_gameskill::resetAccuracyAndPause();
    self.campaignWaiting = undefined;
}

waitForOpening()
{
    self.campaignWaiting = true;
    anim.shootQueue++;
    maps\_utility::flag_waitopen("player_is_invulnerable");
    level thread maps\_gameskill::shootQueueDecrement();
    if (anim.shootQueue > 1)
        wait ((anim.shootQueue-1)*0.2);
    self.campaignWaiting = undefined;
}

// Exposed bolt fire has a follow-through, a possible pause after a hit
// and a rechamber. The generic random shot interval is for other poses.
recoverBolt(stance)
{
    self endon("death");
    self.campaignWaiting = true;
    wait 0.4;
    pause = self maps\_gameskill::waitTimeIfPlayerIsHit();
    if (pause > 0)
        wait pause;
    if (stance == "prone")
        clip = %prone_rechamber;
    else if (stance == "crouch")
        clip = %crouch_rechamber;
    else
        clip = %stand_rechamber;
    speed = 0.9 + randomfloat(0.2);
    // Leave the current motion alone if a scripted order took over.
    wait (getanimlength(clip) / speed + 0.1);
    self.campaignWaiting = undefined;
}

// A reservation can be several rooms away while the actor advances.
atCover()
{
    return isdefined(self.covernode) && distance(self.origin, self.covernode.origin) <= self.goalradius;
}

autoVolley()
{
    if (self atCover())
        return self animscripts\combat_utility::getNumShots();
    count = 4 + randomint(5);
    if (count > self.bulletsInClip)
        count = self.bulletsInClip;
    return count;
}

// The body track owns release. A new attempt retires a listener left
// behind by a pain animation or another order replacing the old clip.
releaseThrow(point, height, targetSlot)
{
    self endon("death");
    self endon("cancel_campaign_throw");
    self waittillmatch("campaign_throw", "fire");
    if (self.grenadeammo <= 0 || !self campaignthrow(point, height, true, targetSlot))
        return;
    self.grenadeammo--;
    if (targetSlot == 0 && isalive(level.player))
        anim.lastPlayerGrenade = gettime() + anim.playerGrenadeBaseTime + randomint(anim.playerGrenadeRangeTime);
    else
        anim.nextAIGrenade = gettime() + 60000 + randomint(60000);
}

startThrow(stance, point)
{
    if (gettime() < 10000 || !isdefined(self.grenadeammo) || self.grenadeammo <= 0 || self.weapon == "mg42" ||
        !isdefined(anim.playerGrenadeBaseTime) || !isdefined(anim.lastPlayerGrenade) ||
        !isdefined(anim.nextAIGrenade) || !self animscripts\combat_utility::grenadeCoolDownElapsed())
        return false;
    if (stance == "stand")
    {
        clip = %stand_grenade_throw;
        height = 80;
    }
    else if (stance == "crouch")
    {
        clip = %crouch_grenade_throw;
        height = 65;
    }
    else
        return false;
    if (!(self atCover()))
        point += animscripts\utility::randomVec(10);
    if (!animhasnotetrack(clip, "fire") || !self campaignthrow(point, height, false))
        return false;
    if (level.gameSkill == 0)
        anim.lastPlayerGrenade = gettime() + 3000;
    self notify("cancel_campaign_throw");
    self setflaggedanimknoballrestart("campaign_throw", clip, %body, 1, 0.1, 1);
    self thread releaseThrow(point, height, self.enemy getentitynumber());
    self campaignpause(getanimlength(clip));
    return true;
}

// The installed player search traces back toward the last sighting.
// For other soldiers the native attack-node test is still unknown.
lostSight(ready)
{
    target = self.campaignTarget;
    self.campaignTarget = undefined;
    self.campaignBurst = 0;
    if (!ready || !isdefined(target) || isdefined(self.campaignWaiting) || isdefined(self.campaignPanzer) ||
        !isdefined(self.enemy) || !isalive(self.enemy) || self.enemy campaigngeneration() != target ||
        !isdefined(self.campaignSight) || !isdefined(self.weapon))
        return;
    point = self.campaignSight;
    if (self.enemy == level.player)
    {
        self.lastEnemySightPos = point;
        if (!(self animscripts\utility::hasSuppressableEnemy()) ||
            !(self animscripts\utility::foundGoodSuppressSpot(self campaignmuzzle())))
            return;
        point = self animscripts\utility::getEnemySightPos();
    }
    if (self atCover())
    {
        if (randomint(100) <= 50)
            return;
    }
    else if (distance(self.origin, self.enemy.origin) < 300 &&
             abs(self.origin[2] + 72 - point[2]) <= 75)
        return;
    self startThrow(self getstance(), point);
}

// The zero waits in ShootVolley and DoAutofire yield within the same
// tick. Count only the explicit holds for an exposed, ready weapon.
firstAim(stance, kind)
{
    if (self atCover() || stance == "prone")
        return self animscripts\weaponlist::waitAfterShot();
    delay = 0;
    if (stance == "crouch")
        delay = 0.2;
    if (kind == "bolt")
        delay += 0.2;
    return delay;
}

engage()
{
    if (isdefined(self.campaignWaiting) || isdefined(self.campaignPanzer) ||
        !isdefined(self.weapon) || !isdefined(self.enemy))
        return;
    gun = anim.aiweapon[tolower(self.weapon)];
    if (!isdefined(gun) || self.weapon == "none")
        return;
    range = weaponmaxdist(self.weapon);
    if (range > 0 && distance(self.origin,self.enemy.origin) > range)
    {
        self.campaignTarget = undefined;
        return;
    }
    stance = self getstance();
    if (stance == "crouch")
        clips = self animscripts\weaponlist::crouchAimShootAnims();
    else
        clips = self animscripts\weaponlist::standAimShootAnims();

    if (!isdefined(self.campaignGun) || self.campaignGun != self.weapon)
    {
        self.campaignGun = self.weapon;
        self animscripts\weaponlist::RefillClip();
    }
    self.campaignSight = self.enemy.origin;
    if (self.enemy == level.player)
        self.campaignSight = self.enemy geteye();
    target = self.enemy campaigngeneration();
    if (!isdefined(self.campaignTarget) || self.campaignTarget != target)
    {
        self.campaignTarget = target;
        self.campaignBurst = 0;
        self.campaignAimTime = gettime();
        if (isdefined(anim.missTime))
        {
            if (gun["type"] == "bolt")
                self maps\_gameskill::resetAccuracyBolt();
            else if (self.enemy == level.player)
                self thread prepareBurst();
            else
                self maps\_gameskill::resetAccuracyAuto();
        }
        self setanim(clips["aim_straight"],1,0);
        first = self firstAim(stance, gun["type"]);
        if (isdefined(anim.missTime) && self.enemy == level.player)
            self campaignpause(first, gun["type"], self.accuracy,
                self.baseAccuracy, anim.difficultyBasedAccuracy, anim.baseAccuracyBolt, self.anim_missTime);
        else
            self campaignpause(first);
        if (first > 0 || isdefined(self.campaignWaiting))
            return;
    }
    if (self.bulletsInClip <= 0)
    {
        if (stance == "prone")
            clip = %reload_prone_rifle;
        else if (stance == "crouch")
            clip = %reload_crouch_rifle;
        else
            clip = %reload_stand_rifle;
        self setanim(clip,1,0);
        self campaignpause(getanimlength(clip));
        self animscripts\weaponlist::RefillClip();
        self.campaignBurst = 0;
        return;
    }
    if (gun["type"] == "auto" && isdefined(anim.startSuppressionDelay) &&
        gettime() >= self.campaignAimTime + anim.startSuppressionDelay * 1000 &&
        self.suppressionwait > 0 && self.isSuppressable && self issuppressed())
    {
        nearest = self getClosestEnemySqDist();
        if (isdefined(nearest) && nearest > 256*256)
        {
            self.campaignBurst = 0;
            return;
        }
    }
    if (self.campaignBurst <= 0)
    {
        self.campaignBurst = 1;
        self.campaignShortened = false;
        if (gun["type"] == "auto")
            self.campaignBurst = self autoVolley();
        else if (gun["type"] == "semi")
            self.campaignBurst = 2 + randomint(2);
    }
    accuracy = self.accuracy;
    if (self.enemy == level.player && isdefined(anim.missTime))
    {
        // The actor's playerInvul thread owns miss timing and recovery.
        if (self.anim_missTime > 0)
            accuracy = 0;
        protected = maps\_utility::flag("player_is_invulnerable");
        if (protected && gun["type"] == "bolt" && isdefined(anim.shootQueue))
        {
            if (anim.shootQueue < 2)
            {
                self thread waitForOpening();
                return;
            }
            anim.shootQueue++;
            level thread maps\_gameskill::shootQueueDecrement();
            accuracy *= 0.2;
        }
        else if (protected || level.player.invul)
            accuracy = 0;
        if (protected && gun["type"] != "bolt" && !self.campaignShortened && !self.anim_nonstopFire)
        {
            remaining = maps\_gameskill::shotsAfterPlayerBecomesInvul();
            if (remaining < self.campaignBurst)
                self.campaignBurst = remaining;
            self.campaignShortened = true;
        }
    }
    if (isdefined(self.campaignLastOrigin) && self.campaignLastOrigin != self.origin)
        accuracy *= anim.runAccuracyMult;
    self.campaignLastOrigin = self.origin;
    if (!self campaignshot(accuracy))
        return;
    self setanim(clips["shoot_straight"],1,0);
    self.bulletsInClip--;
    // shotsAfterPlayerBecomesInvul can return a fractional bound.
    // Subtraction preserves the script's last partial iteration.
    self.campaignBurst -= 1;
    if (accuracy > 0 && gun["type"] == "bolt" && self.enemy == level.player && isdefined(anim.accuracyIncreaseBolt))
    {
        limit = self.baseAccuracy * level.axis_accuracy * anim.difficultyBasedAccuracy;
        self.accuracy += anim.accuracyIncreaseBolt * limit;
        if (self.accuracy > limit)
            self.accuracy = limit;
    }
    if (gun["type"] == "bolt" && !(self atCover()) && isdefined(anim.missTime))
    {
        self thread recoverBolt(stance);
        return;
    }
    delay = self animscripts\weaponlist::shootAnimTime();
    quick = self animscripts\weaponlist::waitAfterShot();
    if (gun["type"] == "semi")
    {
        if (self.campaignBurst <= 0 || self.bulletsInClip <= 0 || delay < quick)
            delay = quick;
    }
    else if (self.campaignBurst <= 0)
        delay += quick;
    self campaignpause(delay);
}

react(weapon, part, amount, yaw, direction, fatal)
{
    // Grenades have projectile definitions but no rifle animation entry.
    if (part == "none" && !isdefined(anim.aiweapon[tolower(weapon)]))
        anim.aiweapon[tolower(weapon)]["type"] = "explosive";
    // PlayHitAnimation and playDeathAnim are normally entered after
    // initAnimTree has transferred the current cover pose to pain.
    if (!isdefined(self.anim_painspecial))
    {
        self.anim_painspecial = "none";
        if (!fatal && isdefined(self.anim_special))
            self.anim_painspecial = self.anim_special;
    }
    self.damageWeapon = weapon;
    self.damageLocation = part;
    self.damageTaken = amount;
    self.damageYaw = yaw;
    self.damageDir = direction;
    if (fatal)
    {
        self animscripts\shared::DropAIWeapon();
        self animscripts\death::playDeathAnim("deathanim",randomint(100));
    }
    else
        self animscripts\pain::PlayHitAnimation();
}

// A scripted firing position can have a point target and no visible
// enemy. Let the installed animation script own aim, sight and timing.
arrive()
{
    if (!isdefined(self.panzer_node) || (!isdefined(self.panzer_pos) && !isdefined(self.panzer_ent)))
        return;
    self endon("death");
    // A normal volley or suppression throw can replace the aim animation
    // before the script notifies the waiting mission of its shot.
    self.campaignPanzer = true;
    self animscripts\exposedcombat::panzerGuyShootsTarget();
    self.campaignPanzer = undefined;
}
